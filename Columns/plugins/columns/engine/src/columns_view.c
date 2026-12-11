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
static const char * const locations[MAX_LEVEL] = {
    "PALMA", "CITY", "VILLAGE", "CAVE", "MEDUSA", "COAST",
    "MOTAVIA", "PORT", "DEZORIS", "CORONA", "LASSIC", "PRISM"
};
static const uint8_t planet_colors[MAX_LEVEL] = {
    EMERALD, SAPPHIRE, EMERALD, AMETHYST, CITRINE, SAPPHIRE,
    AMBER, SAPPHIRE, SAPPHIRE, RUBY, AMETHYST, EMERALD
};
static const char * const themes[] = { "TEMPLE", "DUSK", "SCENES" };
static const char * const music_labels[] = {
    "AUTO", "TITLE", "INTRO", "TOWN", "SHOP", "PALMA", "BATTLE", "CAVE", "CHURCH",
    "VEHICLE", "STORY", "MOTAVIA", "BOSS DNGN", "VILLAGE", "DEZORIS", "MEDUSA TWR",
    "LASSIC", "DARK FALZ", "GAME OVER", "ENDING", "OFF"
};
static const uint16_t hud_palette[] = { INK, RGB(13, 7, 4), RGB(28, 18, 5), RGB(31, 29, 22) };
static const uint16_t ghost_outline[] = { 0, INK, RGB(19, 23, 27), RGB(24, 26, 28) };
static const uint16_t gems[] = {
    INK, RGB(16, 3, 7),  RGB(30, 6, 11), RGB(31, 22, 23),
    INK, RGB(5, 9, 21),  RGB(7, 17, 31), RGB(19, 27, 31),
    INK, RGB(16, 12, 4), RGB(29, 23, 5), RGB(31, 31, 18),
    INK, RGB(3, 13, 10), RGB(4, 26, 14), RGB(21, 31, 23),
    INK, RGB(13, 5, 20), RGB(23, 11, 30), RGB(31, 23, 31),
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
typedef char maps_must_fit_wram[(4u * MAP_SIZE <= RUNTIME_WRAM - MAP_WRAM) ? 1 : -1];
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
    put(8, 0, TILE_RUBY, RUBY);
    put(9, 0, TILE_AMBER, SAPPHIRE);
    put(10, 0, TILE_RUBY, EMERALD);
    if (footer) print_at(2, 17, footer, SAPPHIRE);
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
    for (i = 0; i != 8; ++i) print_at(2, 5u + i, labels[i], i == view.cursor ? AMBER : SAPPHIRE);
    print_right(17, 5, modes[o->mode], HUD);
    unsigned_at(16, 6, o->colors, 2, HUD);
    unsigned_at(16, 7, o->level, 2, HUD);
    unsigned_at(16, 8, START_HEIGHT(*o), 2, HUD);
    print_at(15, 9, o->ghost ? " ON" : "OFF", HUD);
    print_right(17, 10, themes[o->backdrop], HUD);
    print_at(15, 11, o->sound & SOUND_ENABLED ? " ON" : "OFF", HUD);
    print_right(17, 12, music_labels[MUSIC_SELECTION(*o)], HUD);
    rule(2, 17, 13);
    if (saved.has_game) print_at(4, 14, "REPLACE SAVE", view.cursor == 8u ? AMBER : RUBY);
    else print_at(5, 14, "START GAME", view.cursor == 8u ? AMBER : EMERALD);
    put(1, view.cursor == 8u ? 14 : 5u + view.cursor, TILE_POINTER, HUD);
}

static void records(void) {
    uint8_t i;
    char name[4];
    const Record *row = saved.records[view.record_mode][view.record_colors - MIN_COLORS];
    page("RECORDS", "B BACK  LR COLOR");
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
    if (view.cursor) {
        page("HOW TO PLAY", "B BACK  A KEYS");
        put(2, 5, TILE_MAGIC, AMBER);
        print_at(4, 5, "MAGIC COLUMN", AMBER);
        print_at(2, 6, "CLEARS THE COLOR", HUD);
        print_at(2, 7, "IT LANDS ON.", HUD);
        put(2, 9, TILE_MARKED_RUBY, RUBY);
        print_at(4, 9, "FLASH", RUBY);
        print_at(2, 10, "CLEAR THE MARKED", HUD);
        print_at(2, 11, "JEWEL TO WIN.", HUD);
        print_at(2, 13, "TIME ATTACK", SAPPHIRE);
        print_at(2, 14, "SCORE IN 5 MIN.", HUD);
        return;
    }
    page("CONTROLS", "B BACK  A RULES");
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
    uint8_t i = 0, x, y, gem;
    uint8_t scene = game.rules.backdrop == SCENES;
    uint8_t textured = game.rules.backdrop == TEMPLE;
    uint8_t progress = game_progress();
    uint8_t destination = game.level - 1u;
    uint8_t planet = TILE_ORBIT;

    /* The three entry rows show the actual piece, even while it is above
       the playable 7 x 13 well. The dotted line marks the stack limit. */
    frame_box(1, 0, 9, 17);
    for (x = BOARD_X; x != BOARD_X + COLS; ++x) put(x, 3, TILE_GATE, SAPPHIRE);
    put(1, 3, TILE_NOTCH, HUD);
    put(9, 3, TILE_NOTCH, HUD | S_FLIPX);
    for (y = 0; y != 3; ++y) {
        for (x = 10; x != 13; ++x) put(x, y, planet++, planet_colors[destination]);
    }
    print_at(13, 1, locations[destination], HUD);
    for (y = BOARD_Y; y != BOARD_Y + ROWS; ++y) {
        for (x = BOARD_X; x != BOARD_X + COLS; ++x, ++i) {
            gem = game.well[i];
            if (i == FLASH_INDEX && gem && game.rules.mode == FLASH && !game.target_cleared && !(frame & 16u)) {
                put(x, y, TILE_MARKED_RUBY + gem - RUBY, gem);
            } else if (gem && game.marked[i] && game.phase == CLEARING) {
                put(x, y, game.delay > 4u ? TILE_SPARK : TILE_STAR, HUD);
            } else if (gem) {
                draw_jewel(x, y, gem, frame);
            } else if (!scene) {
                put(x, y, textured ? TILE_WELL : 0, STONE);
            }
        }
    }
    print_at(11, 4, "NEXT", SAPPHIRE);
    for (i = 0; i != PIECE_SIZE; ++i) draw_jewel(16, 3u + i, game.next.gems[i], frame);
    rule(11, 18, 6);
    put(11, 6, TILE_STAR, HUD);
    put(18, 6, TILE_STAR, HUD);
    print_at(11, 7, "SCORE", SAPPHIRE);
    print_at(11, 9, "TIME", SAPPHIRE);
    draw_score_and_time();
    print_at(11, 12, "LEVEL", SAPPHIRE);
    unsigned_at(17, 12, game.level, 2, HUD);
    print_at(11, 13, "GEMS", SAPPHIRE);
    unsigned_at(15, 13, game.jewels, game.jewels > 9999u ? 5 : 4, HUD);
    for (i = 0; i != 8; ++i) {
        put(11u + i, 14, i < progress ? TILE_BAR_FULL : TILE_BAR_EMPTY, i < progress ? AMBER : SAPPHIRE);
    }
    if (game.phase == CLEARING || game.phase == SETTLING ||
        (game.chain && game.rules.mode != FLASH)) {
        print_at(11, 15, game.phase == FALLING ? "LAST X" : "CHAIN", AMBER);
        unsigned_at(17, 15, game.chain, 2, HUD);
        unsigned_at(12, 16, game.bonus, 7, HUD);
        put(11, 16, '+' - ' ', HUD);
    } else if (game.rules.mode == FLASH) {
        print_at(11, 16, "CLEAR   ", SAPPHIRE);
        gem = game.well[FLASH_INDEX];
        if (gem) put(17, 16, TILE_MARKED_RUBY + gem - RUBY, gem);
    } else {
        print_at(11, 16, game.rules.mode == STANDARD ? "STANDARD" : "TIME ATK", SAPPHIRE);
    }
}

static void pause_screen(void) {
    page("PAUSED", "START RESUME");
    print_at(2, 4, modes[game.rules.mode], SAPPHIRE);
    print_at(2, 6, "SCORE", STONE);
    unsigned_at(10, 6, game.score, 8, HUD);
    print_at(2, 7, "GEMS", STONE);
    unsigned_at(13, 7, game.jewels, 5, HUD);
    print_at(2, 8, "LEVEL", STONE);
    unsigned_at(16, 8, game.level, 2, HUD);
    rule(2, 17, 10);
    print_at(2, 12, "A      RESUME", EMERALD);
    print_at(2, 14, "SEL/B  SAVE MENU", HUD);
}

static void results(void) {
    uint8_t i;
    static const char * const labels[] = { "", "STACK FULL", "TARGET CLEARED", "TIME UP" };
    page(labels[game.result], view.editing ? "START SAVE B SKIP" : "A RETRY  B MENU");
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

/* Keep the VRAM bank and tile of a changed cell together. Painting an
   entire plane first briefly showed scenery tiles in the jewel palette. */
static void update_span(uint8_t x, uint8_t y, uint8_t width) {
    uint8_t *row = (uint8_t *)0x9800u + (uint16_t)y * 32u + x;
    uint16_t i = (uint16_t)y * W + x;
    for (; width; --width, ++i, ++row) {
        if (visible_colors[i] != colors[i]) {
            VBK_REG = 1;
            columns_write_map_byte(row, colors[i]);
            VBK_REG = 0;
            visible_colors[i] = colors[i];
        }
        if (visible_art[i] != art[i]) {
            columns_write_map_byte(row, art[i]);
            visible_art[i] = art[i];
        }
    }
}

/* Sample the current phase, so a missed frame can never skip a whole blink. */
static void animate_board(uint8_t frame) {
    if (game.rules.mode == FLASH && !game.target_cleared) {
        uint8_t gem = game.well[FLASH_INDEX];
        uint8_t tile = (frame & 16u ? TILE_RUBY : TILE_MARKED_RUBY) + gem - RUBY;
        if (gem && art[16u * W + 5u] != tile) {
            art[16u * W + 5u] = tile;
            update_span(5, 16, 1);
        }
    }
    if (game.next.gems[0] == MAGIC) {
        uint8_t color = 1u + ((frame >> 3u) % 6u);
        if (colors[3u * W + 16u] != color) {
            for (uint8_t y = 3; y != 6; ++y) {
                colors[y * W + 16u] = color;
                update_span(16, y, 1);
            }
        }
    }
}

/* Snap the same three sprites to their landing cells before the SRAM copy
   and board repaint. Resolve may already have selected the next piece. */
void view_lock(uint8_t cell, uint8_t frame) BANKED {
    uint8_t left = (BOARD_X + cell % COLS) * 8u + 8u;
    uint8_t top = (BOARD_Y + cell / COLS) * 8u + 16u;
    for (uint8_t i = 0; i != PIECE_SIZE; ++i, cell += COLS, top += 8u) {
        uint8_t gem = game.well[cell];
        renderer.sprite_gems[i] = gem;
        set_sprite_tile(i, TILE_RUBY + gem - RUBY);
        set_sprite_prop(i, gem == MAGIC ? (frame >> 3u) % 6u : gem - RUBY);
        move_sprite(i, left, top);
        move_sprite(i + PIECE_SIZE, 0, 0);
    }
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
        move_sprite(i, left, top + 16);
    }
    if (game.rules.ghost) {
        for (i = 0; i != PIECE_SIZE; ++i, ++bottom) {
            if (bottom >= 0 && bottom >= game.y + (int8_t)PIECE_SIZE + (offset != 0)) {
                move_sprite(i + PIECE_SIZE, left, (BOARD_Y + bottom) * 8u + 16u);
            }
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

    if (redraw != REDRAW_ALL && !refresh) {
        if (redraw == REDRAW_SCORE_AND_TIME) {
            draw_score_and_time();
            update_span(11, 8, 8);
            update_span(12, 10, 7);
        }
        if (view.screen == BOARD) animate_board(frame);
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
        for (uint8_t y = 0; y != H; ++y) update_span(0, y, W);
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
    if (refresh) {
        refresh_OAM();
        DISPLAY_ON;
    }
}
