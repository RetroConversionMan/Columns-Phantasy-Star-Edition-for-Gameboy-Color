#pragma bank 255

#include <gb/gb.h>
#include <gb/cgb.h>
#include <string.h>
#include "columns_media.h"
#include "columns_tiles.h"
#include "columns_wram.h"

#define W 20u
#define H 18u
#define MAP_SIZE (W * H)
#define BOARD_X 2u
#define BOARD_Y 4u
#define INK RGB(3, 4, 8)
#define HUD 0u
#define STONE 7u
#define FLASH_INDEX ((ROWS - 1u) * COLS + COLS / 2u)

static const char * const modes[] = { "STANDARD", "FLASH", "TIME ATTACK" };
static const char * const themes[] = { "TEMPLE", "DUSK", "SCENES" };
static const char * const music_labels[] = {
    "AUTO", "TITLE", "INTRO", "TOWN", "SHOP", "PALMA", "BATTLE", "CAVE", "CHURCH",
    "VEHICLE", "STORY", "MOTAVIA", "BOSS DNGN", "VILLAGE", "DEZORIS", "MEDUSA TWR",
    "LASSIC", "DARK FALZ", "GAME OVER", "ENDING", "OFF"
};
static const uint16_t hud_palette[] = { INK, RGB(8, 10, 17), RGB(22, 16, 8), RGB(31, 27, 19) };
static const uint16_t ghost_outline[] = { 0, INK, RGB(21, 24, 27), RGB(24, 26, 28) };
static const uint16_t gems[] = {
    INK, RGB(15, 4, 8),  RGB(27, 8, 13), RGB(31, 19, 20),
    INK, RGB(6, 9, 19),  RGB(9, 19, 29), RGB(20, 28, 31),
    INK, RGB(16, 12, 4), RGB(29, 23, 5), RGB(31, 31, 18),
    INK, RGB(4, 14, 13), RGB(6, 22, 15), RGB(18, 31, 23),
    INK, RGB(11, 6, 19), RGB(20, 12, 27), RGB(29, 22, 31),
    INK, RGB(17, 8, 4),  RGB(30, 14, 5), RGB(31, 24, 13),
};
static const uint16_t stone_palettes[MAX_LEVEL][4] = {
    { INK, RGB(5, 7, 12), RGB(9, 13, 19), RGB(18, 22, 27) },
    { INK, RGB(6, 8, 12), RGB(12, 14, 19), RGB(20, 22, 27) },
    { INK, RGB(8, 6, 11), RGB(15, 11, 16), RGB(24, 19, 23) },
    { INK, RGB(5, 9, 10), RGB(8, 15, 15), RGB(18, 25, 24) },
    { INK, RGB(9, 6, 10), RGB(14, 10, 15), RGB(24, 19, 23) },
    { INK, RGB(8, 7, 10), RGB(14, 12, 15), RGB(23, 20, 23) },
    { INK, RGB(5, 8, 12), RGB(8, 15, 19), RGB(17, 24, 29) },
    { INK, RGB(8, 6, 12), RGB(14, 11, 19), RGB(24, 19, 27) },
    { INK, RGB(9, 7, 9), RGB(16, 12, 13), RGB(25, 20, 22) },
    { INK, RGB(5, 9, 12), RGB(10, 16, 17), RGB(20, 25, 27) },
    { INK, RGB(8, 9, 10), RGB(14, 15, 16), RGB(24, 25, 25) },
    { INK, RGB(8, 6, 12), RGB(18, 11, 17), RGB(27, 20, 25) }
};
static const uint16_t dusk_palette[] = { INK, RGB(5, 5, 9), RGB(11, 11, 18), RGB(19, 19, 26) };
static __at(MAP_WRAM) uint8_t art[MAP_SIZE];
static __at(MAP_WRAM + MAP_SIZE) uint8_t colors[MAP_SIZE];
static __at(MAP_WRAM + 2 * MAP_SIZE) uint8_t visible_art[MAP_SIZE];
static __at(MAP_WRAM + 3 * MAP_SIZE) uint8_t visible_colors[MAP_SIZE];
typedef char gameplay_tiles_must_fit_below_title[(TILE_COUNT <= 128u) ? 1 : -1];
typedef char maps_must_fit_wram[(4u * MAP_SIZE <= VIEW_WRAM - MAP_WRAM) ? 1 : -1];
static __at(RENDER_WRAM) struct {
    uint8_t shown_screen, shown_level, sprite_gems[PIECE_SIZE];
    char number[9];
} renderer;

static void put(uint8_t x, uint8_t y, uint8_t tile, uint8_t palette) {
    uint16_t location = y * W + x;
    art[location] = tile;
    colors[location] = palette;
}

static void print_at(uint8_t x, uint8_t y, const char *string, uint8_t palette) {
    uint16_t i = y * W + x;
    while (*string) {
        art[i] = (uint8_t)*string++ - ' ';
        colors[i++] = palette;
    }
}

static void unsigned_at(uint8_t x, uint8_t y, uint32_t value, uint8_t width, uint8_t palette) {
    uint8_t i = width;
    renderer.number[width] = 0;
    do {
        --i;
        renderer.number[i] = '0' + value % 10u;
        value /= 10u;
    } while (i && value);
    while (i) renderer.number[--i] = ' ';
    print_at(x, y, renderer.number, palette);
}

static void time_at(uint8_t x, uint8_t y, uint16_t seconds, uint8_t palette) {
    uint8_t rem = seconds % 60u;
    unsigned_at(x, y, seconds / 60u, 4, palette);
    renderer.number[0] = ':';
    renderer.number[1] = '0' + rem / 10u;
    renderer.number[2] = '0' + rem % 10u;
    renderer.number[3] = 0;
    print_at(x + 4u, y, renderer.number, palette);
}

static void rule(uint8_t left, uint8_t right, uint8_t y) {
    do { put(left, y, TILE_RULE, HUD); } while (++left <= right);
}

static void frame_box(uint8_t x1, uint8_t y1, uint8_t x2, uint8_t y2) {
    uint8_t y;
    put(x1, y1, TILE_NW, HUD);
    put(x2, y1, TILE_NE, HUD);
    put(x1, y2, TILE_SW, HUD);
    put(x2, y2, TILE_SE, HUD);
    rule(x1 + 1u, x2 - 1u, y1);
    rule(x1 + 1u, x2 - 1u, y2);
    for (y = y1 + 1u; y < y2; ++y) {
        put(x1, y, TILE_RAIL, HUD);
        put(x2, y, TILE_RAIL, HUD);
    }
}

static void page(const char *label, const char *footer) {
    frame_box(0, 0, 19, 16);
    print_at(2, 2, label, HUD);
    rule(2, 17, 3);
    if (footer) print_at(2, 17, footer, STONE);
}

static void draw_jewel(uint8_t x, uint8_t y, uint8_t gem, uint8_t frame) {
    uint8_t palette = gem;
    if (gem == MAGIC) palette = 1u + ((frame >> 3u) % 6u);
    put(x, y, TILE_RUBY + gem - RUBY, palette);
}

static void print_right(uint8_t edge, uint8_t y, const char *string, uint8_t palette) {
    print_at(edge + 1u - (uint8_t)strlen(string), y, string, palette);
}

static void options(void) {
    const Options *o = &view.options;
    uint8_t i;
    static const char * const labels[] = { "MODE", "COLORS", "LEVEL", "HEIGHT", "GHOST", "THEME", "SOUND", "MUSIC" };

    page("NEW GAME", "B BACK  LR EDIT");
    for (i = 0; i != 8; ++i) print_at(3, 5u + i, labels[i], STONE);
    print_right(18, 5, modes[o->mode], HUD);
    unsigned_at(16, 6, o->colors, 2, HUD);
    unsigned_at(16, 7, o->level, 2, HUD);
    unsigned_at(16, 8, o->height, 2, HUD);
    print_at(15, 9, o->ghost ? " ON" : "OFF", HUD);
    print_right(17, 10, themes[o->backdrop], HUD);
    print_at(15, 11, o->sound & SOUND_ENABLED ? " ON" : "OFF", HUD);
    print_right(17, 12, music_labels[MUSIC_SELECTION(*o)], HUD);
    rule(2, 17, 13);
    print_at(4, 14, "START GAME", HUD);
    put(1, view.cursor == 8u ? 14 : 5u + view.cursor, TILE_POINTER, HUD);
}

static void records(void) {
    uint8_t i;
    char name[4];
    const Record *row = saved.records[view.record_mode][view.record_colors - MIN_COLORS];
    page("RECORDS", "B BACK  D-PAD");
    print_at(2, 5, modes[view.record_mode], HUD);
    put(14, 5, '0' + view.record_colors - ' ', HUD);
    print_at(15, 5, "COL", STONE);
    print_at(1, 7, "NAME", STONE);
    print_at(6, 7, view.record_mode == FLASH ? "TIME" : "LV", STONE);
    print_at(13, 7, "SCORE", STONE);
    for (i = 0; i != SCORE_ROWS; ++i, ++row) {
        if (row->level) {
            memcpy(name, row->initials, 3);
            name[3] = 0;
            print_at(1, 9 + i, name, HUD);
            if (view.record_mode == FLASH) time_at(4, 9 + i, row->time, HUD);
            else unsigned_at(6, 9 + i, row->level, 2, HUD);
            unsigned_at(11, 9 + i, row->score, 8, HUD);
        } else {
            print_at(1, 9 + i, "---", STONE);
            print_at(18, 9 + i, "-", STONE);
        }
    }
}

static void controls(void) {
    page("CONTROLS", "B BACK");
    print_at(2, 5, "LEFT/RIGHT  MOVE", HUD);
    print_at(2, 6, "DOWN   SOFT DROP", HUD);
    print_at(2, 7, "B      HARD DROP", HUD);
    print_at(2, 8, "A/UP       CYCLE", HUD);
    print_at(2, 9, "START      PAUSE", HUD);
    rule(2, 17, 11);
    print_at(2, 12, "MATCH 3 OR MORE", STONE);
    print_at(2, 13, "IN ANY DIRECTION", STONE);
    print_at(2, 14, "TO CLEAR JEWELS.", STONE);
}

static void draw_score_and_time(void) {
    uint16_t seconds = game.rules.mode == TIME_ATTACK ? TIME_LIMIT - game.time : game.time;
    unsigned_at(11, 8, game.score, 8, HUD);
    time_at(12, 10, seconds, game.rules.mode == TIME_ATTACK && seconds <= 60u ? RUBY : HUD);
}

static void board(uint8_t frame) {
    uint8_t i = 0, x, y, gem, k;
    int8_t bottom = game_bottom();
    uint8_t ghost = game.rules.ghost && game.phase == FALLING;
    uint8_t scene = game.rules.backdrop == SCENES;
    uint8_t textured = game.rules.backdrop == TEMPLE;
    uint8_t label = scene ? HUD : STONE;
    const char *mode = modes[game.rules.mode];

    print_at(2, 1, "COLUMNS", HUD);
    print_at(W - (uint8_t)strlen(mode), 1, mode, label);
    rule(0, 19, 2);
    frame_box(1, 3, 9, 17);
    for (y = BOARD_Y; y != BOARD_Y + ROWS; ++y) {
        for (x = BOARD_X; x != BOARD_X + COLS; ++x, ++i) {
            gem = game.well[i];
            if (i == FLASH_INDEX && gem && game.rules.mode == FLASH && !game.target_cleared && !(frame & 16u)) {
                put(x, y, TILE_MARKED_RUBY + gem - RUBY, gem);
            } else if (gem && game.marked[i] && game.phase == CLEARING && (game.delay & 2u)) {
                put(x, y, TILE_SPARK, HUD);
            } else if (gem) {
                draw_jewel(x, y, gem, frame);
            } else if (!scene) {
                put(x, y, textured ? TILE_WELL : 0, STONE);
            }
        }
    }
    if (ghost && !scene) {
        x = BOARD_X + game.x;
        for (k = 0; k != PIECE_SIZE; ++k) {
            if (bottom + k >= 0) put(x, BOARD_Y + bottom + k, textured ? TILE_GHOST : TILE_GHOST_PLAIN, STONE);
        }
    }
    print_at(11, 4, "NEXT", label);
    for (i = 0; i != PIECE_SIZE; ++i) draw_jewel(16, 3u + i, game.next.gems[i], frame);
    rule(11, 18, 6);
    print_at(11, 7, "SCORE", label);
    print_at(11, 9, "TIME", label);
    draw_score_and_time();
    print_at(11, 12, "LEVEL", label);
    unsigned_at(17, 12, game.level, 2, HUD);
    print_at(11, 13, "GEMS", label);
    unsigned_at(15, 13, game.jewels, 4, HUD);
    rule(11, 18, 14);
    if (game.phase == CLEARING || game.phase == SETTLING) {
        print_at(11, 15, "CHAIN", label);
        unsigned_at(17, 15, game.chain, 2, HUD);
        unsigned_at(12, 16, game.bonus, 7, HUD);
        put(11, 16, '+' - ' ', HUD);
    } else if (game.rules.mode == FLASH) {
        print_at(11, 16, "CLEAR", label);
        print_at(11, 17, "TARGET", HUD);
    }
}

static void pause_screen(void) {
    page("PAUSED", "START RESUME");
    print_at(2, 6, "SCORE", STONE);
    unsigned_at(10, 6, game.score, 8, HUD);
    print_at(2, 8, "LEVEL", STONE);
    unsigned_at(16, 8, game.level, 2, HUD);
    rule(2, 17, 10);
    print_at(2, 12, "A      RESUME", HUD);
    print_at(2, 14, "SEL/B  SAVE MENU", HUD);
}

static void results(void) {
    uint8_t i;
    static const char * const labels[] = { "", "STACK FULL", "TARGET CLEARED", "TIME UP" };
    page(labels[game.result], view.editing ? "START SAVE" : "A RETRY  B MENU");
    print_at(2, 5, "SCORE", STONE);
    unsigned_at(10, 5, game.score, 8, HUD);
    print_at(2, 7, "TIME", STONE);
    time_at(11, 7, game.time, HUD);
    print_at(2, 9, "GEMS", STONE);
    unsigned_at(13, 9, game.jewels, 5, HUD);
    rule(2, 17, 10);
    if (view.editing) {
        print_at(2, 12, "NEW RECORD", HUD);
        for (i = 0; i != 3; ++i) put(12u + 2u * i, 12, view.initials[i] - ' ', HUD);
        put(12u + 2u * view.cursor, 13, '^' - ' ', HUD);
        print_at(2, 15, "UP/DOWN  LETTER", STONE);
    } else {
        print_at(2, 12, modes[game.rules.mode], HUD);
    }
}

static void compose(uint8_t frame) {
    if (view.screen == TITLE) {
        columns_title_map(view.cursor, saved.has_game, art, colors);
        return;
    }
    if (view.screen == BOARD && game.rules.backdrop == SCENES) {
        columns_backdrop_map(game.level, art, colors);
    } else {
        memset(art, 0, MAP_SIZE);
        memset(colors, 0, MAP_SIZE);
    }
    switch (view.screen) {
        case OPTIONS: options(); break;
        case RECORDS: records(); break;
        case CONTROLS: controls(); break;
        case BOARD: board(frame); break;
        case PAUSED: pause_screen(); break;
        case RESULTS: results(); break;
    }
}

void columns_write_map_byte(uint8_t *address, uint8_t value) NONBANKED PRESERVES_REGS(b, c);

static void update_map_row(uint8_t *row, uint8_t *visible, const uint8_t *new_map, uint8_t width) {
    for (; width; --width, ++row, ++visible) {
        uint8_t value = *new_map++;
        if (*visible != value) {
            columns_write_map_byte(row, value);
            *visible = value;
        }
    }
}

static void update_map(uint8_t *visible, const uint8_t *new_map) {
    uint8_t y;
    uint8_t *row = (uint8_t *)0x9800u;
    for (y = 0; y != H; ++y, row += 32u, visible += W, new_map += W) {
        update_map_row(row, visible, new_map, W);
    }
}

static void update_hud_row(uint8_t x, uint8_t y, uint8_t width) {
    uint8_t *row = (uint8_t *)0x9800u + (uint16_t)y * 32u + x;
    uint16_t offset = (uint16_t)y * W + x;
    VBK_REG = 1;
    update_map_row(row, visible_colors + offset, colors + offset, width);
    VBK_REG = 0;
    update_map_row(row, visible_art + offset, art + offset, width);
}

static void move_piece(uint8_t frame) {
    uint8_t i, gem, offset = 0, palette, left;
    int16_t top;
    int8_t bottom;

    for (i = PIECE_SIZE; i != 2u * PIECE_SIZE; ++i) move_sprite(i, 0, 0);

    if (view.screen != BOARD || game.phase != FALLING || game.delay) {
        for (i = 0; i != PIECE_SIZE; ++i) move_sprite(i, 0, 0);
        return;
    }
    bottom = game_bottom();
    left = (BOARD_X + game.x) * 8u + 8u;
    if (game.fall && game.y < bottom) offset = (game.fall << 3u) / game_interval();
    top = ((int16_t)game.y + BOARD_Y) * 8 + offset;
    for (i = 0; i != PIECE_SIZE; ++i, top += 8) {
        gem = game.piece.gems[i];
        palette = gem == MAGIC ? (frame >> 3u) % 6u : gem - RUBY;
        if (renderer.sprite_gems[i] != gem) {
            set_sprite_tile(i, TILE_RUBY + gem - RUBY);
            renderer.sprite_gems[i] = gem;
        }
        set_sprite_prop(i, palette);
        move_sprite(i, left, top >= BOARD_Y * 8 ? top + 16 : 0);
    }
    if (game.rules.backdrop == SCENES && game.rules.ghost) {
        for (i = 0; i != PIECE_SIZE; ++i, ++bottom) {
            if (bottom >= 0) move_sprite(i + PIECE_SIZE, left, (BOARD_Y + bottom) * 8u + 16u);
        }
    }
}

void view_init(void) BANKED {
    renderer.shown_screen = 0xFFu;
    renderer.shown_level = 0;
    memset(renderer.sprite_gems, 0, sizeof(renderer.sprite_gems));
    DISPLAY_OFF;
    LCDC_REG = LCDCF_BGON | LCDCF_BG9800 | LCDCF_BG8000 | LCDCF_OBJON;
    SCX_REG = 0;
    SCY_REG = 0;
    SET_SHADOW_OAM_ADDRESS(shadow_OAM);
    memset(shadow_OAM, 0, sizeof(OAM_item_t) * 40u);
    _map_tile_offset = 0;
    VBK_REG = 0;
    set_bkg_data(0, TILE_COUNT, tiles);
    set_sprite_palette(0, 6, gems);
    set_sprite_palette(7, 1, ghost_outline);
    for (uint8_t i = PIECE_SIZE; i != 2u * PIECE_SIZE; ++i) {
        set_sprite_tile(i, TILE_GHOST_SPRITE);
        set_sprite_prop(i, 7);
    }
    set_bkg_palette(HUD, 1, hud_palette);
    set_bkg_palette(RUBY, 6, gems);
    set_bkg_palette(STONE, 1, stone_palettes[0]);
}

void view_present(uint8_t redraw, uint8_t frame) BANKED {
    uint8_t changed = renderer.shown_screen != view.screen;
    uint8_t level = view.screen == BOARD ? game.level : 1u;
    uint8_t scene = view.screen == BOARD && game.rules.backdrop == SCENES;
    uint8_t refresh = changed || (scene && level != renderer.shown_level);

    if (!redraw && !changed) {
        move_piece(frame);
        return;
    }
    if (redraw == REDRAW_SCORE_AND_TIME && !refresh) {
        draw_score_and_time();
        update_hud_row(11, 8, 8);
        update_hud_row(12, 10, 7);
        move_piece(frame);
        return;
    }

    compose(frame);
    if (refresh) {
        DISPLAY_OFF;
        if (view.screen == TITLE) {
            columns_title_load();
        } else {
            if (renderer.shown_screen == TITLE) {
                set_bkg_palette(HUD, 1, hud_palette);
                set_bkg_palette(RUBY, 6, gems);
            }
            if (scene) columns_backdrop_load(level);
        }
        VBK_REG = 1;
        set_bkg_tiles(0, 0, W, H, colors);
        VBK_REG = 0;
        set_bkg_tiles(0, 0, W, H, art);
        memcpy(visible_art, art, MAP_SIZE);
        memcpy(visible_colors, colors, MAP_SIZE);
        renderer.shown_screen = view.screen;
    } else {
        VBK_REG = 1;
        update_map(visible_colors, colors);
        VBK_REG = 0;
        update_map(visible_art, art);
    }
    if (changed || level != renderer.shown_level) {
        if (!scene && view.screen != TITLE) {
            if (!refresh) wait_vbl_done();
            set_bkg_palette(STONE, 1, (view.screen == BOARD && game.rules.backdrop == DUSK) ?
                            dusk_palette : stone_palettes[level - 1u]);
        }
        renderer.shown_level = level;
    }
    /* Keep the falling sprites visible until the locked jewels are in VRAM. */
    move_piece(frame);
    if (refresh) DISPLAY_ON;
}
