#pragma once
#include <SteppyUtils.h>

// Creates a widget that renders a gender symbol using LVGL draw primitives
// (arc for the circle, lines for the stem/cross or arrow).
// The widget is transparent — place it as a child of any container.
//
//   parent   : parent LVGL object
//   isFemale : true → ♀ (circle + cross stem), false → ♂ (circle + arrow)
//   color    : stroke colour
//   size     : widget width and height in pixels (symbol fits within this square)
lv_obj_t *createGenderSymbol(lv_obj_t *parent, bool isFemale,
                              lv_color_t color, int32_t size);
