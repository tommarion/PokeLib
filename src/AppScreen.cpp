#include "AppScreen.h"
#include "SettingsScreen.h"
#include "DetailScreen.h"
#include "DexData.h"
#include "DexLoader.h"
#include "DataLoader.h"

// ── Feature toggles — comment out to disable for debugging ────────────────────
#define ENABLE_TYPE_BADGES     // coloured type pills on each list button
#define ENABLE_GENDER_SYMBOLS  // ♀/♂ drawn widgets for Nidoran entries
// ─────────────────────────────────────────────────────────────────────────────

#ifdef ENABLE_GENDER_SYMBOLS
#include "GenderSymbol.h"
#endif

// ── Pagination ────────────────────────────────────────────────────────────────
#define PAGE_SIZE 7            // number of list slots; tune if memory is tight

// ── Layout constants ──────────────────────────────────────────────────────────
#define POKEDEX_RED   lv_color_make(0xCC, 0x00, 0x00)
#define HEADER_H      44
#define FILTER_ROW_H  44
#define FOOTER_H      44
// Horizontal inset keeps content away from the display's rounded corners.
#define SIDE_INSET    36

// ── Module state ──────────────────────────────────────────────────────────────
static lv_obj_t *_pokedexScreen   = nullptr;
static lv_obj_t *_settingsScreen  = nullptr;
static lv_obj_t *_filterRow       = nullptr;
static lv_obj_t *_filterToggleLbl = nullptr;
static lv_obj_t *_list            = nullptr;
static lv_obj_t *_pokeButtons[PAGE_SIZE] = {};
static int       _slotPokeIdx[PAGE_SIZE] = {};
static bool      _typeFilter[MAX_TYPES];
static bool      _filterOpen  = false;
static int       _currentPage = 0;

// Pagination footer widgets
static lv_obj_t *_pageLbl = nullptr;
static lv_obj_t *_prevBtn = nullptr;
static lv_obj_t *_nextBtn = nullptr;

// Detail screen (created fresh per tap, destroyed on SCREEN_UNLOADED)
static lv_obj_t *_detailScreen = nullptr;

#ifdef ENABLE_GENDER_SYMBOLS
// One gender symbol widget per slot; nullptr when the slot's Pokémon has none.
static lv_obj_t *_genderSym[PAGE_SIZE] = {};
#endif

// ═════════════════════════════════════════════════════════════════════════════
// Helpers
// ═════════════════════════════════════════════════════════════════════════════

static int32_t listTop() {
    return STATUS_BAR_HEIGHT + HEADER_H + (_filterOpen ? FILTER_ROW_H : 0);
}

static int32_t listH() {
    int32_t total = lv_display_get_vertical_resolution(lv_display_get_default());
    return total - listTop() - FOOTER_H;
}

// When no type filter is checked, treat it as "show all".
static bool anyFilterActive() {
    for (int t = 0; t < g_typeCount; t++) {
        if (_typeFilter[t]) return true;
    }
    return false;
}

static bool pokemonPassesFilter(int i) {
    if (!anyFilterActive()) return true;   // no filter → show everything
    int t1 = (int)g_pokemon[i].type1;
    int t2 = (int)g_pokemon[i].type2;
    return _typeFilter[t1] || (t2 >= 0 && _typeFilter[t2]);
}

static int filteredCount() {
    int n = 0;
    for (int i = 0; i < g_pokeCount; i++) {
        if (pokemonPassesFilter(i)) n++;
    }
    return n;
}

// Returns the global Pokémon index of the n-th entry in the filtered set.
static int filteredPokemonAt(int n) {
    int count = 0;
    for (int i = 0; i < g_pokeCount; i++) {
        if (pokemonPassesFilter(i)) {
            if (count == n) return i;
            count++;
        }
    }
    return -1;
}

#ifdef ENABLE_TYPE_BADGES
// Badge dimensions (px)
#define BADGE_W         62
#define BADGE_H         20
#define BADGE_GAP        5
#define BADGE_MARGIN     8
#define AVAIL_BADGE_W   28
#define AVAIL_BADGE_H   16

static void drawOneBadge(lv_layer_t *layer, lv_area_t area, int typeIdx) {
    lv_draw_rect_dsc_t rect;
    lv_draw_rect_dsc_init(&rect);
    rect.bg_color     = typeColor(typeIdx);
    rect.bg_opa       = LV_OPA_COVER;
    rect.radius       = 4;
    rect.border_width = 0;
    lv_draw_rect(layer, &rect, &area);

    lv_draw_label_dsc_t lbl;
    lv_draw_label_dsc_init(&lbl);
    lbl.color  = lv_color_white();
    lbl.font   = getFontNormal();
    lbl.align  = LV_TEXT_ALIGN_CENTER;
    lbl.text   = typeName(typeIdx);
    lv_draw_label(layer, &lbl, &area);
}

// Encoding in user_data (32-bit):
//   bits  [7:0]  = type1 index (0xFF = sentinel/skip)
//   bits [15:8]  = type2 index (0xFF = single type)
//   bits [23:16] = avail bitmask (AVAIL_FR | AVAIL_LG)
static void drawTypeBadgesOnBtn(lv_event_t *e) {
    if (lv_event_get_code(e) != LV_EVENT_DRAW_MAIN_END) return;

    uint32_t enc   = (uint32_t)(uintptr_t)lv_event_get_user_data(e);
    int      t1    = (int)(enc & 0xFF);
    int      t2    = ((enc >> 8) & 0xFF) == 0xFF ? -1 : (int)((enc >> 8) & 0xFF);
    uint8_t  avail = (uint8_t)((enc >> 16) & 0xFF);

    // Skip placeholder sentinel.
    if (t1 == 0xFF) return;

    lv_obj_t  *btn    = (lv_obj_t *)lv_event_get_target(e);
    lv_layer_t *layer = lv_event_get_layer(e);

    lv_area_t coords;
    lv_obj_get_coords(btn, &coords);

    int32_t cy = (coords.y1 + coords.y2) / 2;
    int32_t x2 = coords.x2 - BADGE_MARGIN;

    if (t2 >= 0) {
        lv_area_t a = {x2 - BADGE_W, cy - BADGE_H / 2, x2, cy + BADGE_H / 2};
        drawOneBadge(layer, a, t2);
        x2 = a.x1 - BADGE_GAP;
    }
    {
        lv_area_t a = {x2 - BADGE_W, cy - BADGE_H / 2, x2, cy + BADGE_H / 2};
        drawOneBadge(layer, a, t1);
        x2 = a.x1 - BADGE_GAP;
    }

    // Version exclusivity badge — only when FR-only or LG-only.
    if (avail == AVAIL_FR || avail == AVAIL_LG) {
        lv_area_t a = {x2 - AVAIL_BADGE_W, cy - AVAIL_BADGE_H / 2,
                       x2,                  cy + AVAIL_BADGE_H / 2};

        lv_draw_rect_dsc_t rect;
        lv_draw_rect_dsc_init(&rect);
        rect.bg_color     = (avail == AVAIL_FR) ? lv_color_hex(0xCC1111)
                                                 : lv_color_hex(0x118833);
        rect.bg_opa       = LV_OPA_COVER;
        rect.radius       = 3;
        rect.border_width = 0;
        lv_draw_rect(layer, &rect, &a);

        lv_draw_label_dsc_t lbl;
        lv_draw_label_dsc_init(&lbl);
        lbl.color  = lv_color_white();
        lbl.font   = getFontNormal();
        lbl.align  = LV_TEXT_ALIGN_CENTER;
        lbl.text   = (avail == AVAIL_FR) ? "FR" : "LG";
        lv_draw_label(layer, &lbl, &a);
    }
}

static void setBadgeData(int slot, int t1, int t2, uint8_t avail) {
    uint32_t enc = (uint32_t)(uint8_t)t1
                 | ((t2 < 0 ? 0xFFu : (uint32_t)(uint8_t)t2) << 8)
                 | ((uint32_t)avail << 16);
    lv_obj_remove_event_cb(_pokeButtons[slot], drawTypeBadgesOnBtn);
    lv_obj_add_event_cb(_pokeButtons[slot], drawTypeBadgesOnBtn,
                        LV_EVENT_DRAW_MAIN_END, (void *)(uintptr_t)enc);

    bool hasAvailBadge = (avail == AVAIL_FR || avail == AVAIL_LG);
    int32_t badgePad = BADGE_MARGIN + BADGE_W
                     + (t2 >= 0 ? BADGE_GAP + BADGE_W : 0)
                     + (hasAvailBadge ? BADGE_GAP + AVAIL_BADGE_W : 0);
    lv_obj_set_style_pad_right(_pokeButtons[slot], badgePad, 0);
}
#endif // ENABLE_TYPE_BADGES

// ═════════════════════════════════════════════════════════════════════════════
// Pagination
// ═════════════════════════════════════════════════════════════════════════════

static void loadPage(int page) {
    int total   = filteredCount();
    int maxPage = (total == 0) ? 0 : (total - 1) / PAGE_SIZE;
    if (page < 0)       page = 0;
    if (page > maxPage) page = maxPage;
    _currentPage = page;

    int start = page * PAGE_SIZE;

    char buf[24];
    for (int slot = 0; slot < PAGE_SIZE; slot++) {
        int pokeIdx = filteredPokemonAt(start + slot);
        _slotPokeIdx[slot] = pokeIdx;

        lv_obj_t *btn = _pokeButtons[slot];

        if (pokeIdx < 0) {
            lv_obj_add_flag(btn, LV_OBJ_FLAG_HIDDEN);
            continue;
        }

        lv_obj_clear_flag(btn, LV_OBJ_FLAG_HIDDEN);

        snprintf(buf, sizeof(buf), "#%03d  %s", pokeIdx + 1, g_pokemon[pokeIdx].name);
        lv_obj_t *lbl = lv_obj_get_child(btn, 0);
        if (lbl) lv_label_set_text(lbl, buf);

#ifdef ENABLE_TYPE_BADGES
        setBadgeData(slot, (int)g_pokemon[pokeIdx].type1, (int)g_pokemon[pokeIdx].type2,
                     g_pokemon[pokeIdx].avail);
#endif

#ifdef ENABLE_GENDER_SYMBOLS
        // Delete any symbol left from a previous page load of this slot.
        if (_genderSym[slot]) {
            lv_obj_delete(_genderSym[slot]);
            _genderSym[slot] = nullptr;
        }
        if (g_pokemon[pokeIdx].flags & POKE_FLAG_FEMALE_SYMBOL) {
            _genderSym[slot] = createGenderSymbol(btn, true,  lv_color_black(), 18);
        } else if (g_pokemon[pokeIdx].flags & POKE_FLAG_MALE_SYMBOL) {
            _genderSym[slot] = createGenderSymbol(btn, false, lv_color_black(), 18);
        }
        if (_genderSym[slot]) {
            // Remove from flex flow so it doesn't drift to the right side,
            // then pin it immediately after the text label.
            lv_obj_add_flag(_genderSym[slot], LV_OBJ_FLAG_FLOATING);
            lv_obj_t *textLbl = lv_obj_get_child(btn, 0);
            if (textLbl) {
                lv_obj_update_layout(btn);   // commit flex positions before aligning
                lv_obj_align_to(_genderSym[slot], textLbl,
                                LV_ALIGN_OUT_RIGHT_MID, 4, 0);
            }
        }
#endif

        lv_obj_invalidate(btn);
    }

    // Scroll list back to top whenever page content changes.
    lv_obj_scroll_to_y(_list, 0, LV_ANIM_OFF);

    // Update page label (fixed-width, so buttons don't shift).
    if (total == 0) {
        lv_label_set_text(_pageLbl, "0 / 0");
    } else {
        snprintf(buf, sizeof(buf), "%d / %d", page + 1, maxPage + 1);
        lv_label_set_text(_pageLbl, buf);
    }

    lv_obj_set_state(_prevBtn, LV_STATE_DISABLED, page == 0);
    lv_obj_set_state(_nextBtn, LV_STATE_DISABLED, page >= maxPage);
}

// ═════════════════════════════════════════════════════════════════════════════
// Event callbacks
// ═════════════════════════════════════════════════════════════════════════════

static void onPokeSelected(lv_event_t *e) {
    int slot    = (int)(intptr_t)lv_event_get_user_data(e);
    int pokeIdx = _slotPokeIdx[slot];
    if (pokeIdx < 0) return;
    // _detailScreen is nulled by DetailScreen the moment back is pressed.
    // If it's still set here, a screen transition is mid-animation — never
    // delete it manually as LVGL is still referencing it; just bail out.
    if (_detailScreen) return;
    _detailScreen = buildDetailScreen(_pokedexScreen, pokeIdx, &_detailScreen);
    lv_screen_load_anim(_detailScreen, LV_SCR_LOAD_ANIM_MOVE_LEFT, 300, 0, false);
}

static void onBackConfirm(lv_event_t *) {
    returnToMainFirmware();
}

static void onBackCancel(lv_event_t *e) {
    lv_obj_t *overlay = (lv_obj_t *)lv_event_get_user_data(e);
    lv_obj_delete(overlay);
}

static void onBackPressed(lv_event_t *) {
    // Semi-transparent full-screen overlay to block touches to the list.
    lv_obj_t *overlay = lv_obj_create(_pokedexScreen);
    lv_obj_set_size(overlay, LV_PCT(100), LV_PCT(100));
    lv_obj_align(overlay, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_color(overlay, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(overlay, LV_OPA_50, 0);
    lv_obj_set_style_border_width(overlay, 0, 0);
    lv_obj_set_style_pad_all(overlay, 0, 0);

    // Popup card centred in overlay.
    lv_obj_t *popup = lv_obj_create(overlay);
    lv_obj_set_size(popup, 220, 130);
    lv_obj_align(popup, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_radius(popup, 12, 0);
    lv_obj_set_style_pad_all(popup, 16, 0);
    lv_obj_set_flex_flow(popup, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(popup, LV_FLEX_ALIGN_SPACE_BETWEEN,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *msg = lv_label_create(popup);
    lv_label_set_text(msg, "Exit PokeDex?");
    lv_obj_set_style_text_font(msg, getFontMedium(), 0);
    lv_obj_set_style_text_align(msg, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_width(msg, LV_PCT(100));

    lv_obj_t *btnRow = lv_obj_create(popup);
    lv_obj_set_size(btnRow, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(btnRow, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(btnRow, 0, 0);
    lv_obj_set_style_pad_all(btnRow, 0, 0);
    lv_obj_set_flex_flow(btnRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btnRow, LV_FLEX_ALIGN_SPACE_EVENLY,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *cancelBtn = lv_btn_create(btnRow);
    lv_obj_set_size(cancelBtn, 80, 38);
    lv_obj_add_event_cb(cancelBtn, onBackCancel, LV_EVENT_CLICKED, overlay);
    lv_obj_t *cancelLbl = lv_label_create(cancelBtn);
    lv_label_set_text(cancelLbl, "Cancel");
    lv_obj_center(cancelLbl);

    lv_obj_t *okBtn = lv_btn_create(btnRow);
    lv_obj_set_size(okBtn, 80, 38);
    lv_obj_set_style_bg_color(okBtn, POKEDEX_RED, 0);
    lv_obj_add_event_cb(okBtn, onBackConfirm, LV_EVENT_CLICKED, NULL);
    lv_obj_t *okLbl = lv_label_create(okBtn);
    lv_label_set_text(okLbl, "OK");
    lv_obj_center(okLbl);
}

static void onSettingsPressed(lv_event_t *) {
    if (!_settingsScreen) {
        _settingsScreen = buildSettingsScreen(_pokedexScreen);
    }
    lv_screen_load_anim(_settingsScreen, LV_SCR_LOAD_ANIM_MOVE_LEFT, 300, 0, false);
}

static void onFilterTogglePressed(lv_event_t *) {
    _filterOpen = !_filterOpen;
    if (_filterOpen) {
        lv_obj_clear_flag(_filterRow, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(_filterToggleLbl, LV_SYMBOL_UP);
    } else {
        lv_obj_add_flag(_filterRow, LV_OBJ_FLAG_HIDDEN);
        lv_label_set_text(_filterToggleLbl, LV_SYMBOL_DOWN);
    }
    lv_obj_set_height(_list, listH());
    lv_obj_align(_list, LV_ALIGN_TOP_MID, 0, listTop());
}

static void onTypeFilterPressed(lv_event_t *e) {
    int t = (int)(intptr_t)lv_event_get_user_data(e);
    lv_obj_t *btn = (lv_obj_t *)lv_event_get_target(e);
    _typeFilter[t] = lv_obj_has_state(btn, LV_STATE_CHECKED);
    loadPage(0);   // reset to first page; loadPage() also scrolls list to top
}

static void onPrevPage(lv_event_t *) {
    loadPage(_currentPage - 1);
}

static void onNextPage(lv_event_t *) {
    loadPage(_currentPage + 1);
}

// ═════════════════════════════════════════════════════════════════════════════
// Screen builder
// ═════════════════════════════════════════════════════════════════════════════

static void buildPokedexScreen(void) {
    // All filters start OFF; anyFilterActive() == false → show all.
    for (int t = 0; t < MAX_TYPES; t++) _typeFilter[t] = false;
    _currentPage = 0;

    _pokedexScreen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(_pokedexScreen, POKEDEX_RED, 0);
    lv_obj_set_style_bg_opa(_pokedexScreen, LV_OPA_COVER, 0);

    // ── Header ───────────────────────────────────────────────────────────────
    lv_obj_t *header = lv_obj_create(_pokedexScreen);
    lv_obj_set_size(header, LV_PCT(100), HEADER_H);
    lv_obj_align(header, LV_ALIGN_TOP_MID, 0, STATUS_BAR_HEIGHT);
    lv_obj_set_style_bg_opa(header, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(header, 0, 0);
    lv_obj_set_style_pad_hor(header, SIDE_INSET, 0);   // inset from rounded corners
    lv_obj_set_style_pad_ver(header, 4, 0);
    lv_obj_set_flex_flow(header, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(header, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *backBtn = lv_btn_create(header);
    lv_obj_set_size(backBtn, 40, 36);
    lv_obj_add_event_cb(backBtn, onBackPressed, LV_EVENT_CLICKED, NULL);
    lv_obj_t *backLbl = lv_label_create(backBtn);
    lv_label_set_text(backLbl, LV_SYMBOL_LEFT);
    lv_obj_center(backLbl);

    lv_obj_t *title = lv_label_create(header);
    lv_label_set_text(title, "PokeDex");
    lv_obj_add_style(title, getStyleTitle(), 0);
    lv_obj_set_style_text_color(title, lv_color_white(), 0);
    lv_obj_set_flex_grow(title, 1);
    lv_obj_set_style_text_align(title, LV_TEXT_ALIGN_CENTER, 0);

    lv_obj_t *filterBtn = lv_btn_create(header);
    lv_obj_set_size(filterBtn, 40, 36);
    lv_obj_add_event_cb(filterBtn, onFilterTogglePressed, LV_EVENT_CLICKED, NULL);
    _filterToggleLbl = lv_label_create(filterBtn);
    lv_label_set_text(_filterToggleLbl, LV_SYMBOL_DOWN);
    lv_obj_center(_filterToggleLbl);

    lv_obj_t *settingsBtn = lv_btn_create(header);
    lv_obj_set_size(settingsBtn, 40, 36);
    lv_obj_add_event_cb(settingsBtn, onSettingsPressed, LV_EVENT_CLICKED, NULL);
    lv_obj_t *settingsLbl = lv_label_create(settingsBtn);
    lv_label_set_text(settingsLbl, LV_SYMBOL_SETTINGS);
    lv_obj_center(settingsLbl);

    // ── Filter row (horizontal scroll strip, hidden until toggled) ────────────
    _filterRow = lv_obj_create(_pokedexScreen);
    lv_obj_set_size(_filterRow, LV_PCT(100), FILTER_ROW_H);
    lv_obj_align(_filterRow, LV_ALIGN_TOP_MID, 0, STATUS_BAR_HEIGHT + HEADER_H);
    lv_obj_set_style_bg_color(_filterRow, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(_filterRow, LV_OPA_50, 0);
    lv_obj_set_style_border_width(_filterRow, 0, 0);
    lv_obj_set_style_pad_hor(_filterRow, 6, 0);
    lv_obj_set_style_pad_ver(_filterRow, 6, 0);
    lv_obj_set_style_pad_column(_filterRow, 6, 0);
    lv_obj_set_flex_flow(_filterRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(_filterRow, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scroll_dir(_filterRow, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(_filterRow, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_flag(_filterRow, LV_OBJ_FLAG_HIDDEN);

    for (int t = 0; t < g_typeCount; t++) {
        lv_color_t tColor = typeColor(t);

        lv_obj_t *typeBtn = lv_btn_create(_filterRow);
        lv_obj_set_size(typeBtn, LV_SIZE_CONTENT, 32);
        lv_obj_set_style_pad_hor(typeBtn, 10, 0);
        lv_obj_set_style_pad_ver(typeBtn, 4, 0);
        lv_obj_set_style_radius(typeBtn, 6, 0);
        lv_obj_set_style_border_width(typeBtn, 0, 0);
        lv_obj_set_style_bg_color(typeBtn, tColor, 0);
        lv_obj_set_style_bg_color(typeBtn, tColor, LV_STATE_CHECKED);
        lv_obj_set_style_opa(typeBtn, LV_OPA_40, 0);          // unchecked = dim
        lv_obj_set_style_opa(typeBtn, LV_OPA_COVER, LV_STATE_CHECKED);
        lv_obj_add_flag(typeBtn, LV_OBJ_FLAG_CHECKABLE);
        // Start unchecked — no filter active means show all.

        lv_obj_t *typeLbl = lv_label_create(typeBtn);
        lv_label_set_text(typeLbl, typeName(t));
        lv_obj_set_style_text_color(typeLbl, lv_color_white(), 0);
        lv_obj_center(typeLbl);

        lv_obj_add_event_cb(typeBtn, onTypeFilterPressed,
                            LV_EVENT_VALUE_CHANGED, (void *)(intptr_t)t);
    }

    // ── Pokémon list ──────────────────────────────────────────────────────────
    _list = lv_list_create(_pokedexScreen);
    lv_obj_set_size(_list, LV_PCT(100), listH());
    lv_obj_align(_list, LV_ALIGN_TOP_MID, 0, listTop());
    lv_obj_set_scrollbar_mode(_list, LV_SCROLLBAR_MODE_ACTIVE);

    // ── Pre-allocate PAGE_SIZE slots ──────────────────────────────────────────
    for (int slot = 0; slot < PAGE_SIZE; slot++) {
        lv_obj_t *btn = lv_list_add_btn(_list, NULL, "");
        _pokeButtons[slot] = btn;

        // Click → detail page. Slot index is stable; loadPage() never recreates slots.
        lv_obj_add_event_cb(btn, onPokeSelected, LV_EVENT_CLICKED, (void *)(intptr_t)slot);

        lv_obj_t *lbl = lv_obj_get_child(btn, 0);
        if (lbl) {
            lv_obj_set_style_text_color(lbl, lv_color_black(), 0);
            lv_obj_set_style_text_font(lbl, getFontLarge(), 0);
            // Prevent flex_grow from stretching the label to full button width;
            // without this, OUT_RIGHT_MID lands at the badge area, not after the text.
            lv_obj_set_style_flex_grow(lbl, 0, 0);
        }

#ifdef ENABLE_TYPE_BADGES
        // Placeholder encoding (0xFF in low byte → sentinel, no badge drawn).
        lv_obj_add_event_cb(btn, drawTypeBadgesOnBtn,
                            LV_EVENT_DRAW_MAIN_END,
                            (void *)(uintptr_t)0x0000FFFFu);
        lv_obj_set_style_pad_right(btn, BADGE_MARGIN + BADGE_W, 0);
#endif
    }

    // ── Footer: pagination controls (centred group) ───────────────────────────
    lv_obj_t *footer = lv_obj_create(_pokedexScreen);
    lv_obj_set_size(footer, LV_PCT(100), FOOTER_H);
    lv_obj_align(footer, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_color(footer, POKEDEX_RED, 0);
    lv_obj_set_style_bg_opa(footer, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(footer, 0, 0);
    lv_obj_set_style_pad_hor(footer, SIDE_INSET, 0);
    lv_obj_set_style_pad_ver(footer, 4, 0);
    lv_obj_set_style_pad_column(footer, 12, 0);
    lv_obj_set_flex_flow(footer, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(footer, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    _prevBtn = lv_btn_create(footer);
    lv_obj_set_size(_prevBtn, 48, 36);
    lv_obj_add_event_cb(_prevBtn, onPrevPage, LV_EVENT_CLICKED, NULL);
    lv_obj_t *prevLbl = lv_label_create(_prevBtn);
    lv_label_set_text(prevLbl, LV_SYMBOL_LEFT);
    lv_obj_center(prevLbl);

    // Fixed-width label so the ← → buttons don't shift as the number changes.
    _pageLbl = lv_label_create(footer);
    lv_obj_set_width(_pageLbl, 72);
    lv_obj_set_style_text_align(_pageLbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(_pageLbl, lv_color_white(), 0);
    lv_label_set_text(_pageLbl, "1 / 1");

    _nextBtn = lv_btn_create(footer);
    lv_obj_set_size(_nextBtn, 48, 36);
    lv_obj_add_event_cb(_nextBtn, onNextPage, LV_EVENT_CLICKED, NULL);
    lv_obj_t *nextLbl = lv_label_create(_nextBtn);
    lv_label_set_text(nextLbl, LV_SYMBOL_RIGHT);
    lv_obj_center(nextLbl);

    // ── Load the first page ───────────────────────────────────────────────────
    loadPage(0);
}

// ═════════════════════════════════════════════════════════════════════════════
// Entry point
// ═════════════════════════════════════════════════════════════════════════════

void loadAppScreen(HWCDC *USBSerial) {
    loadDex(USBSerial);  // must come first — populates g_pokemon, g_types, g_gamePath
    loadMoveData();   // uses g_gamePath to find moves.dat
    setDetailScreenSerial(USBSerial);
    buildPokedexScreen();
    lv_screen_load_anim(_pokedexScreen, LV_SCR_LOAD_ANIM_FADE_IN, 300, 0, false);
    setEscapeBarVisible(false);
    updateDefaultStatusBarColor(true);
}
