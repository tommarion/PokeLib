#include "DetailScreen.h"
#include "DexLoader.h"
#include "PokemonDetailData.h"
#include "DataLoader.h"
#include <HWCDC.h>

// ── Layout constants ───────────────────────────────────────────────────────────
#define POKEDEX_RED    lv_color_make(0xCC, 0x00, 0x00)
#define CARD_BG        lv_color_white()
#define HEADER_H       44
#define STATUS_BAR_H   STATUS_BAR_HEIGHT
#define HEADER_INSET   36   // header sits at the very top of the circle — needs more inset
#define SIDE_INSET     20   // cards lower on screen are fine at 20
#define CARD_RADIUS    8
#define CARD_PAD       10
#define CARD_GAP       8
#define SPRITE_PX      56
#define SPRITE_SCALE   512                               // 256 = 1×, 512 = 2×
#define SPRITE_DISP    (SPRITE_PX * SPRITE_SCALE / 256) // 112px
#define TOP_ROW_H      (SPRITE_DISP + CARD_PAD * 2)     // 132px — sprite card is square

// Sprite path uses g_gamePath at runtime; buffer sized for max path length.
#define SPRITE_PATH_BUF_SIZE 72

// TM/HM bit helpers
#define _TM(n) (1ULL << ((n) - 1))
#define _HM(n) (1ULL << (49 + (n)))

// ── Module state ───────────────────────────────────────────────────────────────
static lv_obj_t  *_pokedexScreen = nullptr;
static lv_obj_t **_selfPtr       = nullptr;  // nulled on back press to prevent double-free
static char       _spritePath[SPRITE_PATH_BUF_SIZE];
static HWCDC     *_serial        = nullptr;

// Pending evo navigation (set by onEvoLinkPressed, executed async).
static struct {
    lv_obj_t  *curScreen;
    lv_obj_t **selfPtr;
    int        targetIdx;
} _evoNav;

// ── TM pagination state ────────────────────────────────────────────────────────
#define TM_PAGE_SIZE 5

static RuntimeDetail _det;               // current Pokémon's detail data
static int     _tmLearnable[50];         // indices (0-49) of learnable TMs
static int     _tmLearnableCount = 0;
static int     _tmPage           = 0;
static int32_t _tmCellW          = 0;
static lv_obj_t *_tmContent  = nullptr;
static lv_obj_t *_tmPageLbl  = nullptr;
static lv_obj_t *_tmPrevBtn  = nullptr;
static lv_obj_t *_tmNextBtn  = nullptr;


#define DLOG(...) do { if (_serial) _serial->printf(__VA_ARGS__); } while(0)

void setDetailScreenSerial(HWCDC *serial) { _serial = serial; }

// ── Widget helpers ─────────────────────────────────────────────────────────────

static void styleCard(lv_obj_t *obj, lv_color_t bg) {
    lv_obj_set_style_bg_color(obj, bg, 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_radius(obj, CARD_RADIUS, 0);
    lv_obj_set_style_pad_all(obj, CARD_PAD, 0);
    lv_obj_set_style_clip_corner(obj, true, 0);
}

static void styleTransparent(lv_obj_t *obj) {
    lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(obj, 0, 0);
    lv_obj_set_style_pad_all(obj, 0, 0);
}

static lv_obj_t *addSectionLabel(lv_obj_t *parent, const char *text) {
    lv_obj_t *lbl = lv_label_create(parent);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_font(lbl, getFontMedium(), 0);
    lv_obj_set_style_text_color(lbl, lv_color_black(), 0);
    lv_obj_set_style_pad_top(lbl, 10, 0);
    lv_obj_set_width(lbl, LV_PCT(100));
    return lbl;
}

static void addDivider(lv_obj_t *parent) {
    lv_obj_t *div = lv_obj_create(parent);
    lv_obj_set_size(div, LV_PCT(100), 1);
    lv_obj_set_style_bg_color(div, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(div, LV_OPA_20, 0);
    lv_obj_set_style_border_width(div, 0, 0);
    lv_obj_set_style_pad_all(div, 0, 0);
}

static lv_obj_t *addBodyLabel(lv_obj_t *parent, const char *text) {
    lv_obj_t *lbl = lv_label_create(parent);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_color(lbl, lv_color_black(), 0);
    lv_obj_set_style_text_font(lbl, getFontNormal(), 0);
    lv_obj_set_width(lbl, LV_PCT(100));
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_WRAP);
    return lbl;
}

// ── Screen lifecycle ───────────────────────────────────────────────────────────

// user_data carries the caller's lv_obj_t** pointer (may be nullptr).
// The guard "*ptr == screen" prevents nulling it when a new detail screen has
// already replaced this one (detail→detail navigation).
static void onDetailScreenUnloaded(lv_event_t *e) {
    lv_obj_t  *screen = (lv_obj_t *)lv_event_get_target(e);
    lv_obj_t **ptr    = (lv_obj_t **)lv_event_get_user_data(e);
    if (ptr && *ptr == screen) *ptr = nullptr;
    lv_obj_delete(screen);
}

// ── Evo link button ────────────────────────────────────────────────────────────
// Navigates to another Pokémon's detail screen; targetIdx passed as user_data.
// Async callback: runs after the click event finishes, so it is safe to delete
// the current screen (and all its children, including the button just clicked).
// Deleting first means only one fully-built detail screen lives in LVGL memory
// at a time, preventing pool exhaustion on Pokémon with many move/TM rows.
static void doEvoNav(void *) {
    // Null the caller's pointer before deleting so dangling refs can't fire.
    if (_evoNav.selfPtr) *_evoNav.selfPtr = nullptr;
    lv_obj_delete(_evoNav.curScreen);

    lv_obj_t *newScreen = buildDetailScreen(_pokedexScreen, _evoNav.targetIdx, _evoNav.selfPtr);
    if (_evoNav.selfPtr) *_evoNav.selfPtr = newScreen;
    lv_screen_load(newScreen);
}

static void onEvoLinkPressed(lv_event_t *e) {
    // Capture everything we need before the async call fires.
    _evoNav.targetIdx = (int)(intptr_t)lv_event_get_user_data(e);
    _evoNav.curScreen = lv_obj_get_screen((lv_obj_t *)lv_event_get_target(e));
    _evoNav.selfPtr   = _selfPtr;
    lv_async_call(doEvoNav, nullptr);
}

static lv_obj_t *makeEvoLink(lv_obj_t *parent, const char *text, int targetIdx) {
    lv_obj_t *btn = lv_btn_create(parent);
    lv_obj_set_size(btn, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(btn, LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_opa(btn, LV_OPA_TRANSP, LV_STATE_PRESSED);
    lv_obj_set_style_border_width(btn, 0, 0);
    lv_obj_set_style_pad_all(btn, 0, 0);
    lv_obj_set_style_shadow_width(btn, 0, 0);
    lv_obj_add_event_cb(btn, onEvoLinkPressed, LV_EVENT_CLICKED,
                        (void *)(intptr_t)targetIdx);
    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_color(lbl, lv_color_hex(0x0044BB), 0);
    lv_obj_set_style_text_font(lbl, getFontNormal(), 0);
    return btn;
}

// ── Move detail popup ──────────────────────────────────────────────────────────

static void onPopupOverlayPressed(lv_event_t *e) {
    lv_obj_delete((lv_obj_t *)lv_event_get_user_data(e));
}

static void showMovePopup(lv_obj_t *screen, const char *moveName, int moveId) {
    MoveStats stats;
    bool hasStats = getMoveStats(moveId, stats);

    // Semi-transparent full-screen overlay — tap outside card to dismiss.
    lv_obj_t *overlay = lv_obj_create(screen);
    lv_obj_set_size(overlay, LV_PCT(100), LV_PCT(100));
    lv_obj_align(overlay, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_bg_color(overlay, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(overlay, LV_OPA_50, 0);
    lv_obj_set_style_border_width(overlay, 0, 0);
    lv_obj_set_style_pad_all(overlay, 0, 0);
    lv_obj_add_event_cb(overlay, onPopupOverlayPressed, LV_EVENT_CLICKED, overlay);

    // Card
    lv_obj_t *card = lv_obj_create(overlay);
    lv_obj_set_width(card, 260);
    lv_obj_set_height(card, LV_SIZE_CONTENT);
    lv_obj_align(card, LV_ALIGN_CENTER, 0, 0);
    lv_obj_set_style_radius(card, 12, 0);
    lv_obj_set_style_pad_all(card, 16, 0);
    lv_obj_set_style_pad_row(card, 10, 0);
    lv_obj_set_style_border_width(card, 0, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(card, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(card, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    // Prevent card taps from bubbling up to the overlay and dismissing it.
    lv_obj_add_event_cb(card, [](lv_event_t *e) { lv_event_stop_bubbling(e); },
                        LV_EVENT_CLICKED, nullptr);

    // Move name
    lv_obj_t *titleLbl = lv_label_create(card);
    lv_label_set_text(titleLbl, moveName);
    lv_obj_set_style_text_font(titleLbl, getFontMedium(), 0);
    lv_obj_set_style_text_color(titleLbl, lv_color_black(), 0);
    lv_obj_set_width(titleLbl, LV_PCT(100));
    lv_obj_set_style_text_align(titleLbl, LV_TEXT_ALIGN_CENTER, 0);

    if (!hasStats) return;

    // Type badge + category badge (centred row)
    {
        lv_obj_t *typeRow = lv_obj_create(card);
        lv_obj_set_size(typeRow, LV_PCT(100), LV_SIZE_CONTENT);
        styleTransparent(typeRow);
        lv_obj_set_flex_flow(typeRow, LV_FLEX_FLOW_ROW);
        lv_obj_set_style_pad_column(typeRow, 6, 0);
        lv_obj_set_flex_align(typeRow, LV_FLEX_ALIGN_CENTER,
                              LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

        int typeIdx = (stats.type == 0xFF || (int)stats.type >= g_typeCount)
                      ? -1 : (int)stats.type;
        if (typeIdx >= 0) {
            lv_obj_t *badge = lv_obj_create(typeRow);
            lv_obj_set_size(badge, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
            lv_obj_set_style_bg_color(badge, typeColor(typeIdx), 0);
            lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
            lv_obj_set_style_border_width(badge, 0, 0);
            lv_obj_set_style_radius(badge, 4, 0);
            lv_obj_set_style_pad_hor(badge, 10, 0);
            lv_obj_set_style_pad_ver(badge, 3, 0);
            lv_obj_clear_flag(badge, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_t *typeLbl = lv_label_create(badge);
            lv_label_set_text(typeLbl, typeName(typeIdx));
            lv_obj_set_style_text_color(typeLbl, lv_color_white(), 0);
            lv_obj_set_style_text_font(typeLbl, getFontNormal(), 0);
        }

        static const char *CAT_NAMES[] = { "Physical", "Special", "Status" };
        if (stats.category <= 2) {
            lv_obj_t *catBadge = lv_obj_create(typeRow);
            lv_obj_set_size(catBadge, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
            lv_obj_set_style_bg_color(catBadge, lv_color_hex(0x555555), 0);
            lv_obj_set_style_bg_opa(catBadge, LV_OPA_COVER, 0);
            lv_obj_set_style_border_width(catBadge, 0, 0);
            lv_obj_set_style_radius(catBadge, 4, 0);
            lv_obj_set_style_pad_hor(catBadge, 10, 0);
            lv_obj_set_style_pad_ver(catBadge, 3, 0);
            lv_obj_clear_flag(catBadge, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_t *catLbl = lv_label_create(catBadge);
            lv_label_set_text(catLbl, CAT_NAMES[stats.category]);
            lv_obj_set_style_text_color(catLbl, lv_color_white(), 0);
            lv_obj_set_style_text_font(catLbl, getFontNormal(), 0);
        }
    }

    // Stats: Power / Accuracy / PP — three equal columns
    lv_obj_t *statsRow = lv_obj_create(card);
    lv_obj_set_size(statsRow, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_bg_opa(statsRow, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(statsRow, 0, 0);
    lv_obj_set_style_pad_all(statsRow, 0, 0);
    lv_obj_clear_flag(statsRow, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_flex_flow(statsRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(statsRow, LV_FLEX_ALIGN_SPACE_EVENLY,
                          LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    char buf[8];
    struct { const char *label; int value; bool dashOnZero; } statDefs[] = {
        { "Power",    stats.power,    true  },
        { "Accuracy", stats.accuracy, true  },
        { "PP",       stats.pp,       false },
    };
    for (auto &s : statDefs) {
        lv_obj_t *col = lv_obj_create(statsRow);
        lv_obj_set_size(col, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(col, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(col, 0, 0);
        lv_obj_set_style_pad_all(col, 0, 0);
        lv_obj_set_style_pad_row(col, 2, 0);
        lv_obj_clear_flag(col, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_flex_flow(col, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(col, LV_FLEX_ALIGN_START,
                              LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

        lv_obj_t *valLbl = lv_label_create(col);
        if (s.dashOnZero && s.value == 0) {
            lv_label_set_text(valLbl, "--");
        } else {
            snprintf(buf, sizeof(buf), "%d", s.value);
            lv_label_set_text(valLbl, buf);
        }
        lv_obj_set_style_text_font(valLbl, getFontMedium(), 0);
        lv_obj_set_style_text_color(valLbl, lv_color_black(), 0);
        lv_obj_set_style_text_align(valLbl, LV_TEXT_ALIGN_CENTER, 0);

        lv_obj_t *keyLbl = lv_label_create(col);
        lv_label_set_text(keyLbl, s.label);
        lv_obj_set_style_text_font(keyLbl, getFontNormal(), 0);
        lv_obj_set_style_text_color(keyLbl, lv_color_hex(0x888888), 0);
        lv_obj_set_style_text_align(keyLbl, LV_TEXT_ALIGN_CENTER, 0);
    }

    // Description
    static char descBuf[136];
    if (getMoveDesc(moveId, descBuf, sizeof(descBuf)) && descBuf[0] != '\0') {
        lv_obj_t *descLbl = lv_label_create(card);
        lv_label_set_text(descLbl, descBuf);
        lv_label_set_long_mode(descLbl, LV_LABEL_LONG_WRAP);
        lv_obj_set_width(descLbl, LV_PCT(100));
        lv_obj_set_style_text_font(descLbl, getFontNormal(), 0);
        lv_obj_set_style_text_color(descLbl, lv_color_hex(0x333333), 0);
        lv_obj_set_style_text_align(descLbl, LV_TEXT_ALIGN_LEFT, 0);
    }
}

static void onMoveRowPressed(lv_event_t *e) {
    int       moveId  = (int)(intptr_t)lv_event_get_user_data(e);
    lv_obj_t *row     = (lv_obj_t *)lv_event_get_current_target(e);
    // Name label is always child index 1 (after the level label).
    lv_obj_t *nameLbl = lv_obj_get_child(row, 1);
    const char *name  = nameLbl ? lv_label_get_text(nameLbl) : "";
    showMovePopup(lv_obj_get_screen(row), name, moveId);
}

static void onDetailBackPressed(lv_event_t *e) {
    // Guard: if selfPtr is already null, a back animation is already in progress.
    // Registering a second SCREEN_UNLOADED callback would cause a double-delete.
    if (!_selfPtr) return;
    *_selfPtr = nullptr;
    _selfPtr  = nullptr;
    // Use lv_obj_get_screen() on the back button itself — always gives the correct
    // detail screen, unlike lv_screen_active() which can return the incoming screen
    // mid-animation and would cause the list screen to be deleted.
    lv_obj_t *screen = lv_obj_get_screen((lv_obj_t *)lv_event_get_target(e));
    lv_obj_add_event_cb(screen, onDetailScreenUnloaded, LV_EVENT_SCREEN_UNLOADED, nullptr);
    lv_screen_load_anim(_pokedexScreen, LV_SCR_LOAD_ANIM_MOVE_RIGHT, 300, 0, false);
}


// ── TM pagination ─────────────────────────────────────────────────────────────

static void loadTmPage(int page) {
    int maxPage = (_tmLearnableCount == 0) ? 0 : (_tmLearnableCount - 1) / TM_PAGE_SIZE;
    if (page < 0)       page = 0;
    if (page > maxPage) page = maxPage;
    _tmPage = page;

    lv_obj_clean(_tmContent);

    int start = page * TM_PAGE_SIZE;
    int end   = start + TM_PAGE_SIZE;
    if (end > _tmLearnableCount) end = _tmLearnableCount;

    char prefix[6];
    for (int j = start; j < end; j++) {
        int i = _tmLearnable[j];
        int machineNum = i + 1;
        snprintf(prefix, sizeof(prefix), "TM%02d", machineNum);

        lv_obj_t *item = lv_obj_create(_tmContent);
        lv_obj_set_width(item, _tmCellW);
        lv_obj_set_height(item, LV_SIZE_CONTENT);
        styleTransparent(item);
        lv_obj_set_style_pad_column(item, 5, 0);
        lv_obj_set_flex_flow(item, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(item, LV_FLEX_ALIGN_START,
                              LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_add_event_cb(item, onMoveRowPressed, LV_EVENT_CLICKED,
                            (void *)(intptr_t)_det.tmHmMoveIds[i]);

        lv_obj_t *macBadge = lv_obj_create(item);
        lv_obj_set_size(macBadge, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
        lv_obj_set_style_bg_color(macBadge, lv_color_hex(0x0055CC), 0);
        lv_obj_set_style_bg_opa(macBadge, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(macBadge, 0, 0);
        lv_obj_set_style_radius(macBadge, 4, 0);
        lv_obj_set_style_pad_hor(macBadge, 5, 0);
        lv_obj_set_style_pad_ver(macBadge, 2, 0);
        lv_obj_clear_flag(macBadge, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_t *prefixLbl = lv_label_create(macBadge);
        lv_label_set_text(prefixLbl, prefix);
        lv_obj_set_style_text_color(prefixLbl, lv_color_white(), 0);
        lv_obj_set_style_text_font(prefixLbl, getFontNormal(), 0);

        lv_obj_t *moveLbl = lv_label_create(item);
        lv_label_set_text(moveLbl, TM_NAMES[i]);
        lv_obj_set_style_text_color(moveLbl, lv_color_black(), 0);
        lv_obj_set_style_text_font(moveLbl, getFontLarge(), 0);
        lv_obj_set_flex_grow(moveLbl, 1);
        lv_label_set_long_mode(moveLbl, LV_LABEL_LONG_CLIP);

        int moveType = getMoveType(_det.tmHmMoveIds[i]);
        if (moveType >= 0) {
            lv_obj_t *typeBadge = lv_obj_create(item);
            lv_obj_set_size(typeBadge, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
            lv_obj_set_style_bg_color(typeBadge, typeColor(moveType), 0);
            lv_obj_set_style_bg_opa(typeBadge, LV_OPA_COVER, 0);
            lv_obj_set_style_border_width(typeBadge, 0, 0);
            lv_obj_set_style_radius(typeBadge, 4, 0);
            lv_obj_set_style_pad_hor(typeBadge, 5, 0);
            lv_obj_set_style_pad_ver(typeBadge, 2, 0);
            lv_obj_clear_flag(typeBadge, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_t *typeLbl = lv_label_create(typeBadge);
            lv_label_set_text(typeLbl, typeName(moveType));
            lv_obj_set_style_text_color(typeLbl, lv_color_white(), 0);
            lv_obj_set_style_text_font(typeLbl, getFontNormal(), 0);
        }
    }

    if (_tmLearnableCount == 0) {
        addBodyLabel(_tmContent, "None");
    }

    // Update nav controls.
    char buf[12];
    snprintf(buf, sizeof(buf), "%d / %d", page + 1, maxPage + 1);
    lv_label_set_text(_tmPageLbl, buf);
    lv_obj_set_state(_tmPrevBtn, LV_STATE_DISABLED, page == 0);
    lv_obj_set_state(_tmNextBtn, LV_STATE_DISABLED, page >= maxPage);
}

static void onTmPrev(lv_event_t *) { loadTmPage(_tmPage - 1); }
static void onTmNext(lv_event_t *) { loadTmPage(_tmPage + 1); }

// ── Post-settle invalidate ─────────────────────────────────────────────────────
// LV_CACHE_DEF_SIZE is 0 so decoded images are not cached between render passes.
// After the transition animation the display switches to incremental (dirty-only)
// redraws; the image area may not be flagged dirty, so it never gets its first
// settled render. Force a full invalidate of the screen after it loads to
// guarantee at least one complete render pass with the image in place.
static void onScreenLoaded(lv_event_t *e) {
    lv_obj_invalidate((lv_obj_t *)lv_event_get_target(e));
}

// ── Screen builder ─────────────────────────────────────────────────────────────
lv_obj_t *buildDetailScreen(lv_obj_t *pokedexScreen, int pokeIdx, lv_obj_t **selfPtr) {
    _pokedexScreen = pokedexScreen;
    _selfPtr       = selfPtr;

    bool dataOk = loadPokemonDetail(pokeIdx, _det);
    DLOG("[%s] dataOk=%d\n", g_pokemon[pokeIdx].name, (int)dataOk);

    const char *name = g_pokemon[pokeIdx].name;
    int          t1  = (int)g_pokemon[pokeIdx].type1;
    int          t2  = (int)g_pokemon[pokeIdx].type2;

    // Y positions
    int32_t topRowY = STATUS_BAR_H + HEADER_H + CARD_GAP;
    int32_t bodyY   = topRowY + TOP_ROW_H + CARD_GAP;
    int32_t screenW = lv_display_get_horizontal_resolution(lv_display_get_default());
    int32_t screenH = lv_display_get_vertical_resolution(lv_display_get_default());
    int32_t bodyH   = screenH - bodyY - CARD_GAP;

    // ── Root screen ───────────────────────────────────────────────────────────
    lv_obj_t *screen = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(screen, POKEDEX_RED, 0);
    lv_obj_set_style_bg_opa(screen, LV_OPA_COVER, 0);

    // ── Header ────────────────────────────────────────────────────────────────
    lv_obj_t *header = lv_obj_create(screen);
    lv_obj_set_size(header, LV_PCT(100), HEADER_H);
    lv_obj_align(header, LV_ALIGN_TOP_MID, 0, STATUS_BAR_H);
    styleTransparent(header);
    lv_obj_set_style_pad_hor(header, HEADER_INSET, 0);
    lv_obj_set_style_pad_ver(header, 4, 0);
    lv_obj_set_flex_flow(header, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(header, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *backBtn = lv_btn_create(header);
    lv_obj_set_size(backBtn, 40, 36);
    lv_obj_add_event_cb(backBtn, onDetailBackPressed, LV_EVENT_CLICKED, NULL);
    lv_obj_t *backLbl = lv_label_create(backBtn);
    lv_label_set_text(backLbl, LV_SYMBOL_LEFT);
    lv_obj_center(backLbl);

    lv_obj_t *titleLbl = lv_label_create(header);
    lv_label_set_text(titleLbl, name);
    lv_obj_add_style(titleLbl, getStyleTitle(), 0);
    lv_obj_set_style_text_color(titleLbl, lv_color_white(), 0);
    lv_obj_set_flex_grow(titleLbl, 1);
    lv_obj_set_style_text_align(titleLbl, LV_TEXT_ALIGN_CENTER, 0);

    char numBuf[8];
    snprintf(numBuf, sizeof(numBuf), "#%03d", pokeIdx + 1);
    lv_obj_t *numLbl = lv_label_create(header);
    lv_label_set_text(numLbl, numBuf);
    lv_obj_set_style_text_color(numLbl, lv_color_white(), 0);
    lv_obj_set_style_text_font(numLbl, getFontNormal(), 0);

    // ── Top row: sprite card (left) + info card (right) ───────────────────────
    lv_obj_t *topRow = lv_obj_create(screen);
    lv_obj_set_size(topRow, LV_PCT(100), TOP_ROW_H);
    lv_obj_align(topRow, LV_ALIGN_TOP_MID, 0, topRowY);
    styleTransparent(topRow);
    lv_obj_set_style_pad_hor(topRow, SIDE_INSET, 0);
    lv_obj_set_style_pad_column(topRow, CARD_GAP, 0);
    lv_obj_set_flex_flow(topRow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(topRow, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    // ── Card 1: Sprite ────────────────────────────────────────────────────────
    lv_obj_t *spriteCard = lv_obj_create(topRow);
    lv_obj_set_size(spriteCard, TOP_ROW_H, LV_PCT(100)); // square
    styleCard(spriteCard, lv_color_white());

    if (getSdInitialized()) {
        // Prefer .jpg if present — some sprites fail to decode via LodePNG (PNG).
        // JPEG files are pre-rendered at 128px (2x source) so TJpgDec's tile
        // decoder can be used at 1x scale, which it handles correctly.
        char jpgPath[SPRITE_PATH_BUF_SIZE];
        snprintf(jpgPath, sizeof(jpgPath),
                 "S:%s/sprites/%03d.jpg", g_gamePath, pokeIdx + 1);
        lv_fs_file_t probe;
        const bool useJpeg = (lv_fs_open(&probe, jpgPath, LV_FS_MODE_RD) == LV_FS_RES_OK);
        if (useJpeg) lv_fs_close(&probe);

        snprintf(_spritePath, sizeof(_spritePath),
                 "S:%s/sprites/%03d.%s", g_gamePath, pokeIdx + 1,
                 useJpeg ? "jpg" : "png");

        lv_obj_t *img = lv_image_create(spriteCard);
        lv_image_set_src(img, _spritePath);
        // PNG: 2x scale (64px source → 128px rendered, clipped to SPRITE_DISP).
        // JPEG: 1x scale (JPEG pre-rendered at 128px = 2x, clipped to SPRITE_DISP).
        lv_image_set_scale(img, useJpeg ? 256 : SPRITE_SCALE);
        lv_obj_set_size(img, SPRITE_DISP, SPRITE_DISP);
        lv_obj_center(img);
    } else {
        DLOG("DetailScreen: SD not ready, skipping sprite\n");
        lv_obj_t *ph = lv_obj_create(spriteCard);
        lv_obj_set_size(ph, SPRITE_DISP, SPRITE_DISP);
        lv_obj_set_style_bg_color(ph, lv_color_hex(0x888888), 0);
        lv_obj_set_style_bg_opa(ph, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(ph, 0, 0);
        lv_obj_set_style_radius(ph, 4, 0);
        lv_obj_center(ph);
    }

    // ── Card 2: Types (top) + Evolution (below) ───────────────────────────────
    lv_obj_t *infoCard = lv_obj_create(topRow);
    lv_obj_set_flex_grow(infoCard, 1);
    lv_obj_set_height(infoCard, TOP_ROW_H);
    styleCard(infoCard, CARD_BG);
    lv_obj_set_style_pad_row(infoCard, CARD_PAD, 0);
    lv_obj_set_flex_flow(infoCard, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(infoCard, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

    // Type badges — horizontal row
    lv_obj_t *typeRow = lv_obj_create(infoCard);
    lv_obj_set_size(typeRow, LV_PCT(100), LV_SIZE_CONTENT);
    styleTransparent(typeRow);
    lv_obj_set_style_pad_column(typeRow, 6, 0);
    lv_obj_set_flex_flow(typeRow, LV_FLEX_FLOW_ROW);

    auto makeBadge = [&](lv_obj_t *parent, int typeIdx) {
        lv_obj_t *badge = lv_obj_create(parent);
        lv_obj_set_size(badge, LV_SIZE_CONTENT, 24);
        lv_obj_set_style_bg_color(badge, typeColor(typeIdx), 0);
        lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(badge, 0, 0);
        lv_obj_set_style_radius(badge, 4, 0);
        lv_obj_set_style_pad_hor(badge, 8, 0);
        lv_obj_set_style_pad_ver(badge, 2, 0);
        lv_obj_t *lbl = lv_label_create(badge);
        lv_label_set_text(lbl, typeName(typeIdx));
        lv_obj_set_style_text_color(lbl, lv_color_white(), 0);
        lv_obj_set_style_text_font(lbl, getFontNormal(), 0);
        lv_obj_center(lbl);
    };

    makeBadge(typeRow, t1);
    if (t2 >= 0) makeBadge(typeRow, t2);

    // Version exclusivity badge (FR / LG only)
    uint8_t avail = dataOk ? g_pokemon[pokeIdx].avail : AVAIL_BOTH;
    if (avail == AVAIL_FR || avail == AVAIL_LG) {
        lv_obj_t *availBadge = lv_obj_create(typeRow);
        lv_obj_set_size(availBadge, LV_SIZE_CONTENT, 24);
        lv_obj_set_style_bg_color(availBadge,
            (avail == AVAIL_FR) ? lv_color_hex(0xCC1111) : lv_color_hex(0x118833), 0);
        lv_obj_set_style_bg_opa(availBadge, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(availBadge, 0, 0);
        lv_obj_set_style_radius(availBadge, 4, 0);
        lv_obj_set_style_pad_hor(availBadge, 8, 0);
        lv_obj_set_style_pad_ver(availBadge, 2, 0);
        lv_obj_clear_flag(availBadge, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_t *availLbl = lv_label_create(availBadge);
        lv_label_set_text(availLbl, (avail == AVAIL_FR) ? "FireRed" : "LeafGreen");
        lv_obj_set_style_text_color(availLbl, lv_color_white(), 0);
        lv_obj_set_style_text_font(availLbl, getFontNormal(), 0);
        lv_obj_center(availLbl);
    }

    // Evolution — below types in info card (clickable links)
    bool hasPreEvo      = dataOk && _det.preEvoName[0] != '\0';
    bool preEvoInDex    = hasPreEvo && _det.preEvoIdx != 0xFF;
    bool hasEvoTo       = dataOk && _det.evoCount > 0;

    if (hasPreEvo) {
        char fromBuf[48];
        const char *preEvoDisplayName = preEvoInDex
            ? g_pokemon[_det.preEvoIdx].name
            : _det.preEvoName;
        snprintf(fromBuf, sizeof(fromBuf), "From: %s", preEvoDisplayName);
        if (preEvoInDex) {
            makeEvoLink(infoCard, fromBuf, (int)_det.preEvoIdx);
        } else {
            // Pre-evolution exists but isn't in this dex — show as plain text.
            lv_obj_t *lbl = lv_label_create(infoCard);
            lv_label_set_text(lbl, fromBuf);
            lv_obj_set_style_text_color(lbl, lv_color_hex(0x888888), 0);
            lv_obj_set_style_text_font(lbl, getFontNormal(), 0);
        }
    }

    if (hasEvoTo) {
        char evoBuf[64];
        for (int i = 0; i < _det.evoCount; i++) {
            const RuntimeEvo &evo = _det.evos[i];
            if (evo.targetIdx == 0xFF) continue;  // target not in this dex, skip
            const char *toName    = g_pokemon[evo.targetIdx].name;
            switch (evo.method) {
                case EVO_LEVEL:
                    snprintf(evoBuf, sizeof(evoBuf), "To: %s Lv.%d", toName, evo.param);
                    break;
                case EVO_TRADE:
                    snprintf(evoBuf, sizeof(evoBuf), "To: %s (Trade)", toName);
                    break;
                case EVO_TRADE_ITEM:
                    snprintf(evoBuf, sizeof(evoBuf), "To: %s (Trade w/ %s)", toName,
                             evo.note[0] ? evo.note : "item");
                    break;
                case EVO_STONE:
                    snprintf(evoBuf, sizeof(evoBuf), "To: %s (%s)", toName,
                             evo.note[0] ? evo.note : "stone");
                    break;
                default:
                    snprintf(evoBuf, sizeof(evoBuf), "To: %s", toName);
            }
            makeEvoLink(infoCard, evoBuf, (int)evo.targetIdx);
        }
    }

    if (!hasPreEvo && !hasEvoTo) {
        addBodyLabel(infoCard, "Does not evolve");
    }

    // ── Card 3: Tabbed body ───────────────────────────────────────────────────
#define TAB_BAR_H 32

    lv_obj_t *tabview = lv_tabview_create(screen);
    lv_tabview_set_tab_bar_position(tabview, LV_DIR_TOP);
    lv_tabview_set_tab_bar_size(tabview, TAB_BAR_H);
    lv_obj_set_size(tabview, screenW - 2 * SIDE_INSET, bodyH);
    lv_obj_align(tabview, LV_ALIGN_TOP_MID, 0, bodyY);
    lv_obj_set_style_bg_color(tabview, CARD_BG, 0);
    lv_obj_set_style_bg_opa(tabview, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(tabview, 0, 0);
    lv_obj_set_style_radius(tabview, CARD_RADIUS, 0);
    lv_obj_set_style_clip_corner(tabview, true, 0);
    lv_obj_set_style_pad_all(tabview, 0, 0);

    // Tab bar styling
    lv_obj_t *tabBar = lv_tabview_get_tab_bar(tabview);
    lv_obj_set_style_bg_color(tabBar, lv_color_hex(0xEEEEEE), 0);
    lv_obj_set_style_bg_opa(tabBar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(tabBar, 0, 0);
    lv_obj_set_style_pad_all(tabBar, 0, 0);
    // Active tab indicator: red underline via bottom border on checked buttons
    lv_obj_set_style_border_color(tabBar, POKEDEX_RED, LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_border_width(tabBar, 3, LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_border_side(tabBar, LV_BORDER_SIDE_BOTTOM, LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(tabBar, POKEDEX_RED, LV_PART_ITEMS | LV_STATE_CHECKED);
    lv_obj_set_style_text_color(tabBar, lv_color_hex(0x888888), LV_PART_ITEMS);
    lv_obj_set_style_text_font(tabBar, getFontNormal(), LV_PART_ITEMS);

    lv_obj_t *tab1 = lv_tabview_add_tab(tabview, "Moves");
    lv_obj_t *tab2 = lv_tabview_add_tab(tabview, "TM");
    lv_obj_t *tab3 = lv_tabview_add_tab(tabview, "HM");

    // Common tab content styling
    auto styleTab = [](lv_obj_t *tab) {
        lv_obj_set_style_bg_color(tab, lv_color_white(), 0);
        lv_obj_set_style_pad_hor(tab, CARD_PAD, 0);
        lv_obj_set_style_pad_top(tab, CARD_PAD, 0);
        lv_obj_set_style_pad_bottom(tab, 48, 0);
        lv_obj_set_style_pad_row(tab, 4, 0);
        lv_obj_set_flex_flow(tab, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(tab, LV_FLEX_ALIGN_START,
                              LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
        lv_obj_set_scrollbar_mode(tab, LV_SCROLLBAR_MODE_ACTIVE);
    };
    styleTab(tab1);
    // TM/HM tabs use ROW_WRAP so items flow directly into two columns.
    // pad_column=0 ensures two cells of exactly tabInnerW/2 each fill the row.
    styleTab(tab2);
    lv_obj_set_flex_flow(tab2, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_column(tab2, 0, 0);
    styleTab(tab3);
    lv_obj_set_flex_flow(tab3, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_style_pad_column(tab3, 0, 0);

    if (!dataOk) {
        addBodyLabel(tab1, "Data unavailable (SD card not ready)");
        return screen;
    }

    // ── Tab 1: Locations + Moves ──────────────────────────────────────────────
    addSectionLabel(tab1, "Locations");
    addDivider(tab1);
    addBodyLabel(tab1, _det.locations[0] ? _det.locations : "Evolve only");

    addSectionLabel(tab1, "Moves");
    addDivider(tab1);

    char moveBuf[32];
    for (int i = 0; i < _det.moveCount; i++) {
        const RuntimeMove &m = _det.moves[i];

        lv_obj_t *row = lv_obj_create(tab1);
        lv_obj_set_size(row, LV_PCT(100), LV_SIZE_CONTENT);
        styleTransparent(row);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, LV_FLEX_ALIGN_START,
                              LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_add_event_cb(row, onMoveRowPressed, LV_EVENT_CLICKED,
                            (void *)(intptr_t)m.id);

        lv_obj_t *lvlLbl = lv_label_create(row);
        if (m.level == 1 && i > 0 && _det.moves[i - 1].level == 1) {
            lv_label_set_text(lvlLbl, "     ");
        } else if (m.level == 1) {
            lv_label_set_text(lvlLbl, "Lv. 1");
        } else {
            snprintf(moveBuf, sizeof(moveBuf), "Lv.%2d", m.level);
            lv_label_set_text(lvlLbl, moveBuf);
        }
        lv_obj_set_style_text_color(lvlLbl, lv_color_black(), 0);
        lv_obj_set_style_text_font(lvlLbl, getFontNormal(), 0);
        lv_obj_set_width(lvlLbl, 52);

        lv_obj_t *nameLbl = lv_label_create(row);
        lv_label_set_text(nameLbl, m.name);
        lv_obj_set_style_text_color(nameLbl, lv_color_black(), 0);
        lv_obj_set_style_text_font(nameLbl, getFontLarge(), 0);
        lv_obj_set_flex_grow(nameLbl, 1);

        int moveType = getMoveType(m.id);
        if (moveType >= 0) {
            lv_obj_t *badge = lv_obj_create(row);
            lv_obj_set_size(badge, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
            lv_obj_set_style_bg_color(badge, typeColor(moveType), 0);
            lv_obj_set_style_bg_opa(badge, LV_OPA_COVER, 0);
            lv_obj_set_style_border_width(badge, 0, 0);
            lv_obj_set_style_radius(badge, 4, 0);
            lv_obj_set_style_pad_hor(badge, 5, 0);
            lv_obj_set_style_pad_ver(badge, 2, 0);
            lv_obj_clear_flag(badge, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_t *typeLbl = lv_label_create(badge);
            lv_label_set_text(typeLbl, typeName(moveType));
            lv_obj_set_style_text_color(typeLbl, lv_color_white(), 0);
            lv_obj_set_style_text_font(typeLbl, getFontNormal(), 0);
        }
    }

    // Helper: adds TM/HM entries directly to `parent` (a ROW_WRAP tab page).
    // Each item has explicit width cellW = tabInnerW/2 so exactly two fit per row.
    auto buildMachineTab = [&](lv_obj_t *parent, int slotStart, int slotEnd,
                               int32_t cellW, lv_color_t badgeColor,
                               const char *prefix3) {
        bool any = false;
        char prefix[6];
        for (int i = slotStart; i < slotEnd; i++) {
            if (!(_det.tmHmMask & (1ULL << i))) continue;
            any = true;

            int machineNum = (i < 50) ? (i + 1) : (i - 49);
            snprintf(prefix, sizeof(prefix), "%s%02d", prefix3, machineNum);

            lv_obj_t *item = lv_obj_create(parent);
            lv_obj_set_width(item, cellW);
            lv_obj_set_height(item, LV_SIZE_CONTENT);
            styleTransparent(item);
            lv_obj_set_style_pad_column(item, 5, 0);
            lv_obj_set_flex_flow(item, LV_FLEX_FLOW_ROW);
            lv_obj_set_flex_align(item, LV_FLEX_ALIGN_START,
                                  LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
            lv_obj_add_event_cb(item, onMoveRowPressed, LV_EVENT_CLICKED,
                                (void *)(intptr_t)_det.tmHmMoveIds[i]);

            lv_obj_t *macBadge = lv_obj_create(item);
            lv_obj_set_size(macBadge, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
            lv_obj_set_style_bg_color(macBadge, badgeColor, 0);
            lv_obj_set_style_bg_opa(macBadge, LV_OPA_COVER, 0);
            lv_obj_set_style_border_width(macBadge, 0, 0);
            lv_obj_set_style_radius(macBadge, 4, 0);
            lv_obj_set_style_pad_hor(macBadge, 5, 0);
            lv_obj_set_style_pad_ver(macBadge, 2, 0);
            lv_obj_clear_flag(macBadge, LV_OBJ_FLAG_SCROLLABLE);
            lv_obj_t *prefixLbl = lv_label_create(macBadge);
            lv_label_set_text(prefixLbl, prefix);
            lv_obj_set_style_text_color(prefixLbl, lv_color_white(), 0);
            lv_obj_set_style_text_font(prefixLbl, getFontNormal(), 0);

            lv_obj_t *moveLbl = lv_label_create(item);
            lv_label_set_text(moveLbl, TM_NAMES[i]);
            lv_obj_set_style_text_color(moveLbl, lv_color_black(), 0);
            lv_obj_set_style_text_font(moveLbl, getFontLarge(), 0);
            lv_obj_set_flex_grow(moveLbl, 1);
            lv_label_set_long_mode(moveLbl, LV_LABEL_LONG_CLIP);

            int moveType = getMoveType(_det.tmHmMoveIds[i]);
            if (moveType >= 0) {
                lv_obj_t *typeBadge = lv_obj_create(item);
                lv_obj_set_size(typeBadge, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
                lv_obj_set_style_bg_color(typeBadge, typeColor(moveType), 0);
                lv_obj_set_style_bg_opa(typeBadge, LV_OPA_COVER, 0);
                lv_obj_set_style_border_width(typeBadge, 0, 0);
                lv_obj_set_style_radius(typeBadge, 4, 0);
                lv_obj_set_style_pad_hor(typeBadge, 5, 0);
                lv_obj_set_style_pad_ver(typeBadge, 2, 0);
                lv_obj_clear_flag(typeBadge, LV_OBJ_FLAG_SCROLLABLE);
                lv_obj_t *typeLbl = lv_label_create(typeBadge);
                lv_label_set_text(typeLbl, typeName(moveType));
                lv_obj_set_style_text_color(typeLbl, lv_color_white(), 0);
                lv_obj_set_style_text_font(typeLbl, getFontNormal(), 0);
            }
        }
        if (!any) addBodyLabel(parent, "None");
    };

    // Force LVGL to resolve the tabview/tab sizes before we query them.
    lv_obj_update_layout(tabview);
    int32_t tabInnerW = lv_obj_get_content_width(tab2);
    DLOG("screenW=%d tabview w=%d  tab2 w=%d padL=%d padR=%d contentW=%d\n",
         (int)screenW,
         (int)lv_obj_get_width(tabview),
         (int)lv_obj_get_width(tab2),
         (int)lv_obj_get_style_pad_left(tab2,  LV_PART_MAIN),
         (int)lv_obj_get_style_pad_right(tab2, LV_PART_MAIN),
         (int)tabInnerW);

    // ── Tab 2: TMs (slots 0–49) — paginated ─────────────────────────────────────
    // Precompute learnable TM indices so loadTmPage can iterate without scanning
    // the full 50-slot bitmask on every page turn.
    _tmLearnableCount = 0;
    for (int i = 0; i < 50; i++) {
        if (_det.tmHmMask & (1ULL << i)) _tmLearnable[_tmLearnableCount++] = i;
    }
    _tmCellW = tabInnerW;
    _tmPage  = 0;

    // Remove bottom padding so page content fits without triggering scroll.
    lv_obj_set_style_pad_bottom(tab2, 0, 0);

    // Content area — sized to its children; nav row follows below it.
    _tmContent = lv_obj_create(tab2);
    lv_obj_set_width(_tmContent, LV_PCT(100));
    lv_obj_set_height(_tmContent, LV_SIZE_CONTENT);
    styleTransparent(_tmContent);
    lv_obj_set_flex_flow(_tmContent, LV_FLEX_FLOW_COLUMN);

    // Nav row — matches AppScreen pagination style, sits at the bottom.
    lv_obj_t *tmNav = lv_obj_create(tab2);
    lv_obj_set_width(tmNav, LV_PCT(100));
    lv_obj_set_height(tmNav, LV_SIZE_CONTENT);
    styleTransparent(tmNav);
    lv_obj_set_style_pad_hor(tmNav, SIDE_INSET, 0);
    lv_obj_set_style_pad_ver(tmNav, 4, 0);
    lv_obj_set_style_pad_column(tmNav, 12, 0);
    lv_obj_set_flex_flow(tmNav, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(tmNav, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    _tmPrevBtn = lv_btn_create(tmNav);
    lv_obj_set_size(_tmPrevBtn, 48, 36);
    lv_obj_add_event_cb(_tmPrevBtn, onTmPrev, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *prevLbl = lv_label_create(_tmPrevBtn);
    lv_label_set_text(prevLbl, LV_SYMBOL_LEFT);
    lv_obj_center(prevLbl);

    _tmPageLbl = lv_label_create(tmNav);
    lv_obj_set_width(_tmPageLbl, 72);
    lv_obj_set_style_text_align(_tmPageLbl, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_color(_tmPageLbl, lv_color_black(), 0);
    lv_obj_set_style_text_font(_tmPageLbl, getFontNormal(), 0);

    _tmNextBtn = lv_btn_create(tmNav);
    lv_obj_set_size(_tmNextBtn, 48, 36);
    lv_obj_add_event_cb(_tmNextBtn, onTmNext, LV_EVENT_CLICKED, nullptr);
    lv_obj_t *nextLbl = lv_label_create(_tmNextBtn);
    lv_label_set_text(nextLbl, LV_SYMBOL_RIGHT);
    lv_obj_center(nextLbl);

    loadTmPage(0);

    // ── Tab 3: HMs (slots 50–57) ─────────────────────────────────────────────
    buildMachineTab(tab3, 50, 58, tabInnerW, lv_color_hex(0x007744), "HM");

    // Load sprite after the screen transition settles to avoid decode/evict race.
    lv_obj_add_event_cb(screen, onScreenLoaded, LV_EVENT_SCREEN_LOADED, nullptr);

    return screen;
}
