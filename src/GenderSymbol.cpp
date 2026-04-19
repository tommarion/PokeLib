#include "GenderSymbol.h"

// ── Per-widget data ───────────────────────────────────────────────────────────
struct GenderSymData {
    bool       isFemale;
    lv_color_t color;
};

// ── Draw callback ─────────────────────────────────────────────────────────────
//
// Geometry reference (proportions out of 20 units, origin = top-left):
//
//   Female ♀                  Male ♂
//   ┌──────────┐              ┌──────────┐
//   │    ○     │  circle @    │       ╱→ │  arrow tip @ (17,3)
//   │    │     │  (10,7) r=5  │      ╱   │  shaft to (11,10)
//   │   ─┼─    │  stem+cross  │    ○     │  circle @ (7,13) r=5
//   └──────────┘              └──────────┘
//
// All coordinates are scaled by (size/20) at draw time.
//
static void drawGenderSymbol(lv_event_t *e) {
    lv_event_code_t code = lv_event_get_code(e);

    if (code == LV_EVENT_DELETE) {
        delete (GenderSymData *)lv_event_get_user_data(e);
        return;
    }
    if (code != LV_EVENT_DRAW_MAIN) return;

    GenderSymData *d     = (GenderSymData *)lv_event_get_user_data(e);
    lv_obj_t      *obj   = (lv_obj_t *)lv_event_get_target(e);
    lv_layer_t    *layer = lv_event_get_layer(e);

    lv_area_t coords;
    lv_obj_get_coords(obj, &coords);
    const int32_t x0     = coords.x1;
    const int32_t y0     = coords.y1;
    const int32_t sz     = lv_area_get_width(&coords);   // widget is square
    const int32_t stroke = LV_MAX(1, sz / 10);

    // Helper macro: scale a 0-20 unit value to actual pixels
    #define S(n) (x0 + (sz * (n) / 20))   // x offset
    #define T(n) (y0 + (sz * (n) / 20))   // y offset

    // ── Arc (circle) descriptor — shared between male and female ─────────────
    lv_draw_arc_dsc_t arc;
    lv_draw_arc_dsc_init(&arc);
    arc.color       = d->color;
    arc.opa         = LV_OPA_COVER;
    arc.width       = stroke;
    arc.start_angle = 0;
    arc.end_angle   = 360;

    // ── Line descriptor — shared between all line segments ───────────────────
    lv_draw_line_dsc_t line;
    lv_draw_line_dsc_init(&line);
    line.color       = d->color;
    line.opa         = LV_OPA_COVER;
    line.width       = stroke;
    line.round_start = 1;
    line.round_end   = 1;

    if (d->isFemale) {
        // ── ♀  circle centred in upper half ──────────────────────────────────
        arc.center.x = S(10);
        arc.center.y = T(7);
        arc.radius   = sz * 5 / 20;
        lv_draw_arc(layer, &arc);

        // Vertical stem: bottom of circle → near bottom edge
        line.p1.x = S(10);  line.p1.y = T(12);
        line.p2.x = S(10);  line.p2.y = T(19);
        lv_draw_line(layer, &line);

        // Horizontal crossbar at ~80 % height
        line.p1.x = S(4);   line.p1.y = T(16);
        line.p2.x = S(16);  line.p2.y = T(16);
        lv_draw_line(layer, &line);

    } else {
        // ── ♂  circle in lower-left, arrow to top-right ───────────────────────
        arc.center.x = S(7);
        arc.center.y = T(13);
        arc.radius   = sz * 5 / 20;
        lv_draw_arc(layer, &arc);

        // Diagonal shaft from top-right of circle to arrow tip
        line.p1.x = S(11);  line.p1.y = T(10);
        line.p2.x = S(17);  line.p2.y = T(3);
        lv_draw_line(layer, &line);

        // Arrow head — horizontal bar (pointing left from tip)
        line.p1.x = S(12);  line.p1.y = T(3);
        line.p2.x = S(17);  line.p2.y = T(3);
        lv_draw_line(layer, &line);

        // Arrow head — vertical bar (pointing down from tip)
        line.p1.x = S(17);  line.p1.y = T(3);
        line.p2.x = S(17);  line.p2.y = T(8);
        lv_draw_line(layer, &line);
    }

    #undef S
    #undef T
}

// ── Public API ────────────────────────────────────────────────────────────────
lv_obj_t *createGenderSymbol(lv_obj_t *parent, bool isFemale,
                              lv_color_t color, int32_t size) {
    lv_obj_t *sym = lv_obj_create(parent);
    lv_obj_remove_style_all(sym);           // strip theme defaults
    lv_obj_set_size(sym, size, size);
    lv_obj_set_scrollbar_mode(sym, LV_SCROLLBAR_MODE_OFF);
    lv_obj_clear_flag(sym, LV_OBJ_FLAG_SCROLLABLE);

    GenderSymData *data = new GenderSymData{isFemale, color};
    lv_obj_add_event_cb(sym, drawGenderSymbol, LV_EVENT_DRAW_MAIN, data);
    lv_obj_add_event_cb(sym, drawGenderSymbol, LV_EVENT_DELETE,    data);

    return sym;
}
