#include "SettingsScreen.h"

// ── Module state ──────────────────────────────────────────────────────────────
static lv_obj_t *_pokedexScreen = nullptr;
static bool      _audioEnabled  = true;

#define POKEDEX_RED lv_color_make(0xCC, 0x00, 0x00)

// ═════════════════════════════════════════════════════════════════════════════
// Helpers
// ═════════════════════════════════════════════════════════════════════════════

// Creates a labelled settings row.  Returns the row container so the caller
// can attach the control widget to it.
static lv_obj_t *makeSettingsRow(lv_obj_t *parent, const char *labelText) {
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_set_size(row, LV_PCT(100), 48);
    lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(row, 0, 0);
    lv_obj_set_style_pad_hor(row, 12, 0);
    lv_obj_set_style_pad_ver(row, 0, 0);
    lv_obj_set_scrollbar_mode(row, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *lbl = lv_label_create(row);
    lv_label_set_text(lbl, labelText);
    lv_obj_set_style_text_color(lbl, lv_color_white(), 0);
    lv_obj_set_flex_grow(lbl, 1);

    return row;
}

// ═════════════════════════════════════════════════════════════════════════════
// Event callbacks
// ═════════════════════════════════════════════════════════════════════════════

static void onBackPressed(lv_event_t *) {
    lv_screen_load_anim(_pokedexScreen, LV_SCR_LOAD_ANIM_MOVE_RIGHT, 300, 0, false);
}

static void onAudioToggled(lv_event_t *e) {
    lv_obj_t *sw = (lv_obj_t *)lv_event_get_target(e);
    _audioEnabled = lv_obj_has_state(sw, LV_STATE_CHECKED);
    // Future: call a mute/unmute helper here once SteppyUtils exposes one.
}

// ═════════════════════════════════════════════════════════════════════════════
// Screen builder
// ═════════════════════════════════════════════════════════════════════════════

lv_obj_t *buildSettingsScreen(lv_obj_t *pokedexScreen) {
    _pokedexScreen = pokedexScreen;

    lv_obj_t *screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(screen, POKEDEX_RED, 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);

    // ── Header ───────────────────────────────────────────────────────────────
    lv_obj_t *header = lv_obj_create(screen);
    lv_obj_set_size(header, LV_PCT(100), 44);
    lv_obj_align(header, LV_ALIGN_TOP_MID, 0, STATUS_BAR_HEIGHT);
    lv_obj_set_style_bg_opa(header, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(header, 0, 0);
    lv_obj_set_style_pad_hor(header, 8, 0);
    lv_obj_set_style_pad_ver(header, 4, 0);
    lv_obj_set_flex_flow(header, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(header, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    // Back button — returns to PokéDex list, not to main firmware
    lv_obj_t *backBtn = lv_btn_create(header);
    lv_obj_set_size(backBtn, 40, 36);
    lv_obj_add_event_cb(backBtn, onBackPressed, LV_EVENT_CLICKED, NULL);
    lv_obj_t *backLbl = lv_label_create(backBtn);
    lv_label_set_text(backLbl, LV_SYMBOL_LEFT);
    lv_obj_center(backLbl);

    lv_obj_t *title = lv_label_create(header);
    lv_label_set_text(title, "Settings");
    lv_obj_add_style(title, getStyleTitle(), 0);
    lv_obj_set_style_text_color(title, lv_color_white(), 0);
    lv_obj_set_flex_grow(title, 1);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);

    // Invisible spacer — balances the back button so the title stays centred
    lv_obj_t *spacer = lv_obj_create(header);
    lv_obj_set_size(spacer, 40, 36);
    lv_obj_set_style_bg_opa(spacer, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(spacer, 0, 0);

    // ── Settings body ─────────────────────────────────────────────────────────
    int32_t bodyTop = STATUS_BAR_HEIGHT + 44;
    int32_t bodyH   = lv_display_get_vertical_resolution(lv_display_get_default())
                      - bodyTop;

    lv_obj_t *body = lv_obj_create(screen);
    lv_obj_set_size(body, LV_PCT(100), bodyH);
    lv_obj_align(body, LV_ALIGN_TOP_MID, 0, bodyTop);
    lv_obj_set_style_bg_opa(body, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(body, 0, 0);
    lv_obj_set_style_pad_hor(body, 8, 0);
    lv_obj_set_style_pad_top(body, 16, 0);
    lv_obj_set_style_pad_bottom(body, 8, 0);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(body, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_row(body, 8, 0);
    lv_obj_set_scroll_dir(body, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(body, LV_SCROLLBAR_MODE_OFF);

    // ── Row 1: Generation ─────────────────────────────────────────────────────
    lv_obj_t *genRow = makeSettingsRow(body, "Generation");
    lv_obj_t *genDd  = lv_dropdown_create(genRow);
    lv_dropdown_set_options(genDd, "Gen 1");
    lv_obj_set_size(genDd, 140, 36);

    // ── Row 2: Game ───────────────────────────────────────────────────────────
    lv_obj_t *gameRow = makeSettingsRow(body, "Game");
    lv_obj_t *gameDd  = lv_dropdown_create(gameRow);
    lv_dropdown_set_options(gameDd, "FireRed / LeafGreen");
    lv_obj_set_size(gameDd, 200, 36);

    // ── Row 3: Audio ──────────────────────────────────────────────────────────
    lv_obj_t *audioRow = makeSettingsRow(body, "Audio");
    lv_obj_t *audioSw  = lv_switch_create(audioRow);
    if (_audioEnabled) {
        lv_obj_add_state(audioSw, LV_STATE_CHECKED);
    }
    lv_obj_add_event_cb(audioSw, onAudioToggled, LV_EVENT_VALUE_CHANGED, NULL);

    return screen;
}
