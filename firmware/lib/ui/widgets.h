// Kleine Bausteine im Cockpit-Look für LVGL: gerade Ecken (Wunsch des Nutzers), dünne Linien, eine Schrift.
#pragma once
#include <lvgl.h>

#include "design_tokens.h"
#include "fonts.h"

namespace ui {

lv_obj_t* box(lv_obj_t* parent, int x, int y, int w, int h, uint32_t rgb);         // schlicht, ohne Rahmen
lv_obj_t* panel(lv_obj_t* parent, int x, int y, int w, int h, uint32_t borderRgb);  // mit dünnem Rahmen
lv_obj_t* text(lv_obj_t* parent, int x, int y, int w, const lv_font_t* font, uint32_t rgb, const char* content,
               lv_text_align_t align = LV_TEXT_ALIGN_LEFT);

struct Button {
  lv_obj_t* frame;
  lv_obj_t* label;
};
// Löst beim Berühren aus, nicht erst beim Loslassen: fühlt sich direkt an.
Button button(lv_obj_t* parent, int x, int y, int w, int h, const char* content, lv_event_cb_t onPress, void* user = nullptr);

// Ändern nur, wenn nötig: jeder LVGL-Setter löst sonst ein Neuzeichnen aus.
void setText(lv_obj_t* label, const char* content);
void setTextColor(lv_obj_t* label, uint32_t rgb);
void setFill(lv_obj_t* o, uint32_t rgb);
void setActive(const Button& b, bool active);    // orange, wenn gerade aktiv
void setEnabled(const Button& b, bool enabled);  // gedämpft und nicht drückbar

}  // namespace ui
