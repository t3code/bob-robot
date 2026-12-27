#ifdef ARDUINO
#include "display.h"

#include <Arduino_GFX_Library.h>
#include <esp_heap_caps.h>
#include <base64.h>
#include <lvgl.h>

#include <algorithm>

namespace {

constexpr int kBufferLines = 48;

Arduino_CO5300* panel = nullptr;
ui::DisplayConfig config;
uint32_t frames = 0;
bool flipped = false;
uint16_t* shot = nullptr;  // nur während eines Bildschirmfotos
ui::TouchSource touchSource = nullptr;

uint32_t tickMs() { return millis(); }

void flush(lv_display_t* display, const lv_area_t* area, uint8_t* pixels) {
  auto* px = reinterpret_cast<uint16_t*>(pixels);
  const int w = lv_area_get_width(area), h = lv_area_get_height(area);
  if (shot)
    for (int y = 0; y < h; ++y) memcpy(shot + (area->y1 + y) * config.widthPx + area->x1, px + y * w, w * sizeof(uint16_t));
  if (flipped) {
    std::reverse(px, px + w * h);
    panel->draw16bitRGBBitmap(config.widthPx - 1 - area->x2, config.heightPx - 1 - area->y2, px, w, h);
  } else {
    panel->draw16bitRGBBitmap(area->x1, area->y1, px, w, h);
  }
  if (lv_display_flush_is_last(display)) ++frames;
  lv_display_flush_ready(display);
}

// Das Panel nimmt nur gerade Startkoordinaten und gerade Größen an.
void roundArea(lv_event_t* event) {
  auto* area = static_cast<lv_area_t*>(lv_event_get_param(event));
  area->x1 &= ~1;
  area->y1 &= ~1;
  area->x2 |= 1;
  area->y2 |= 1;
}

void readTouch(lv_indev_t*, lv_indev_data_t* data) {
  int16_t xPx = 0, yPx = 0;
  data->state = touchSource(xPx, yPx) ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
  data->point.x = xPx;
  data->point.y = yPx;
}

}  // namespace

namespace ui {

bool displayPanelBegin(const DisplayConfig& c) {
  config = c;
  auto* bus = new Arduino_ESP32QSPI(c.cs, c.clk, c.d0, c.d1, c.d2, c.d3);
  panel = new Arduino_CO5300(bus, c.reset, 0, c.widthPx, c.heightPx, c.columnOffsetPx);
  if (!panel->begin()) return false;
  panel->fillScreen(0);
  displaySetBrightness(180);
  return true;
}

bool displayLvglBegin(uint32_t framePeriodMs, TouchSource touch) {
  lv_init();
  lv_tick_set_cb(tickMs);
  const size_t bytes = config.widthPx * kBufferLines * sizeof(uint16_t);
  void* buffer = heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  lv_display_t* display = lv_display_create(config.widthPx, config.heightPx);
  if (!buffer || !display) return false;
  lv_display_set_flush_cb(display, flush);
  lv_display_add_event_cb(display, roundArea, LV_EVENT_INVALIDATE_AREA, nullptr);
  lv_display_set_buffers(display, buffer, nullptr, bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_timer_set_period(lv_display_get_refr_timer(display), framePeriodMs);
  touchSource = touch;
  lv_indev_t* pointer = lv_indev_create();
  lv_indev_set_type(pointer, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(pointer, readTouch);
  lv_timer_set_period(lv_indev_get_read_timer(pointer), framePeriodMs);
  return true;
}

void displaySetBrightness(uint8_t level) { panel->setBrightness(level); }
void displaySetFlipped(bool on) { flipped = on; }

void displayScreenshot(Print& out) {
  const int pixels = config.widthPx * config.heightPx;
  auto* copy = static_cast<uint16_t*>(heap_caps_malloc(pixels * sizeof(uint16_t), MALLOC_CAP_SPIRAM));
  if (!copy) return;
  shot = copy;
  lv_obj_invalidate(lv_screen_active());
  lv_refr_now(nullptr);
  shot = nullptr;
  out.printf("\nSHOT %d %d\n", config.widthPx, config.heightPx);
  constexpr int kChunkBytes = 384;
  for (int i = 0; i < pixels * 2; i += kChunkBytes) {
    out.println("~" + base64::encode(reinterpret_cast<uint8_t*>(copy) + i, std::min(kChunkBytes, pixels * 2 - i)) + "~");
    out.flush();
  }
  out.println("ENDSHOT");
  free(copy);
}

uint32_t displayFrameCount() { return frames; }

}  // namespace ui
#endif
