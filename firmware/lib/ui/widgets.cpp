#ifdef ARDUINO
#include "widgets.h"

#include <cstring>

namespace ui {
lv_obj_t* box(lv_obj_t* parent, int x, int y, int w, int h, uint32_t rgb) {
  lv_obj_t* o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
  lv_obj_set_style_bg_color(o, lv_color_hex(rgb), 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_scrollable(o, false);
  lv_obj_set_clickable(o, false);
  return o;
}

lv_obj_t* panel(lv_obj_t* parent, int x, int y, int w, int h, uint32_t borderRgb) {
  lv_obj_t* o = box(parent, x, y, w, h, tokens::kColorSurfaceRgb);
  lv_obj_set_style_border_width(o, tokens::kLineWidthPx, 0);
  lv_obj_set_style_border_color(o, lv_color_hex(borderRgb), 0);
  return o;
}

lv_obj_t* text(lv_obj_t* parent, int x, int y, int w, const lv_font_t* font, uint32_t rgb, const char* content, lv_text_align_t align) {
  lv_obj_t* l = lv_label_create(parent);
  lv_obj_set_pos(l, x, y);
  lv_obj_set_width(l, w);
  lv_obj_set_style_text_align(l, align, 0);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, lv_color_hex(rgb), 0);
  lv_label_set_text(l, content);
  return l;
}

Button button(lv_obj_t* parent, int x, int y, int w, int h, const char* content, lv_event_cb_t onClick, void* user) {
  Button b;
  b.frame = panel(parent, x, y, w, h, tokens::kColorTextMutedRgb);
  lv_obj_set_clickable(b.frame, true);
  lv_obj_set_style_bg_color(b.frame, lv_color_hex(tokens::kColorLineRgb), LV_STATE_PRESSED);
  if (onClick) lv_obj_add_event_cb(b.frame, onClick, LV_EVENT_CLICKED, user);
  b.label = text(b.frame, 0, 0, w - 8, &bob_mono_20, tokens::kColorHudRgb, content, LV_TEXT_ALIGN_CENTER);
  lv_obj_center(b.label);
  return b;
}

void setText(lv_obj_t* label, const char* content) {
  if (strcmp(lv_label_get_text(label), content)) lv_label_set_text(label, content);
}

void setTextColor(lv_obj_t* label, uint32_t rgb) {
  const lv_color_t c = lv_color_hex(rgb);
  if (!lv_color_eq(lv_obj_get_style_text_color(label, LV_PART_MAIN), c)) lv_obj_set_style_text_color(label, c, 0);
}

void setFill(lv_obj_t* o, uint32_t rgb) {
  const lv_color_t c = lv_color_hex(rgb);
  if (!lv_color_eq(lv_obj_get_style_bg_color(o, LV_PART_MAIN), c)) lv_obj_set_style_bg_color(o, c, 0);
}

void setActive(const Button& b, bool active) {
  if (lv_obj_has_state(b.frame, LV_STATE_CHECKED) == active) return;
  lv_obj_set_state(b.frame, LV_STATE_CHECKED, active);
  setFill(b.frame, active ? tokens::kColorActiveRgb : tokens::kColorSurfaceRgb);
  setTextColor(b.label, active ? tokens::kColorBackgroundRgb : tokens::kColorHudRgb);
}

void setEnabled(const Button& b, bool enabled) {
  if (lv_obj_has_state(b.frame, LV_STATE_DISABLED) == !enabled) return;
  lv_obj_set_state(b.frame, LV_STATE_DISABLED, !enabled);
  lv_obj_set_style_border_color(b.frame, lv_color_hex(enabled ? tokens::kColorTextMutedRgb : tokens::kColorLineRgb), 0);
  setTextColor(b.label, enabled ? tokens::kColorHudRgb : tokens::kColorTextMutedRgb);
}

}  // namespace ui
#endif
