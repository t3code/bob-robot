// AMOLED (CO5300) mit LVGL. Alle Aufrufe nur aus dem UI-Task.
#pragma once
#include <cstdint>

class Print;

namespace ui {

struct DisplayConfig {
  int8_t cs, clk, d0, d1, d2, d3, reset;
  int16_t widthPx, heightPx, columnOffsetPx;
};

bool displayPanelBegin(const DisplayConfig& config);  // setzt auch den Touch zurück (gemeinsame Reset-Leitung)
using TouchSource = bool (*)(int16_t& xPx, int16_t& yPx);  // true, solange berührt
bool displayLvglBegin(uint32_t framePeriodMs, TouchSource touch);
void displaySetBrightness(uint8_t level);
void displaySetFlipped(bool flipped);  // Bild um 180 Grad, danach alles neu zeichnen lassen
void displayScreenshot(Print& out);     // Bild als Base64 (RGB565), siehe tools/screenshot.py
uint32_t displayFrameCount();

}  // namespace ui
