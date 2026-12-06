#pragma bank 255

#include <gb/cgb.h>
#include "bankdata.h"
#include "columns_media.h"
#include "columns_title.inc"

#define SCREEN_WIDTH 20u
#define MAP_BYTES 360u
#define PALETTE_BYTES 64u
#define MENU_STRIP_BYTES (2u * TITLE_MENU_WIDTH)
#define EXTRA_TILE_START 128u
#define FIRST_CHUNK (TITLE_TILE_COUNT < 128u ? TITLE_TILE_COUNT : 128u)
#define SECOND_CHUNK (TITLE_TILE_COUNT < 256u ? TITLE_TILE_COUNT - 128u : 128u)

extern const uint8_t columns_title_data[];

void columns_title_load(void) BANKED {
    uint16_t palettes[32];
    const uint8_t *data = columns_title_data + PALETTE_BYTES + 2u * MAP_BYTES
                         + TITLE_MENU_STATES * MENU_STRIP_BYTES;

    MemcpyBanked(palettes, columns_title_data, sizeof(palettes), TITLE_BANK);
    set_bkg_palette(0, 8, palettes);

    VBK_REG = 1;
    SetBankedBkgData(0, FIRST_CHUNK, data, TITLE_BANK);
#if TITLE_TILE_COUNT > 128u
    SetBankedBkgData(128, SECOND_CHUNK, data + 128u * 16u, TITLE_BANK);
#endif
    VBK_REG = 0;
#if TITLE_TILE_COUNT > 256u
    /* Keep the gameplay tiles below 128 available when returning to the board. */
    SetBankedBkgData(EXTRA_TILE_START, TITLE_TILE_COUNT - 256u, data + 256u * 16u, TITLE_BANK);
#endif
}

void columns_title_map(uint8_t cursor, uint8_t can_resume, uint8_t *tiles, uint8_t *attrs) BANKED {
    uint8_t row, variant, base = 0;
    uint16_t offset;
    const uint8_t *strip;
    const uint8_t *map = columns_title_data + PALETTE_BYTES;
    const uint8_t *menus = map + 2u * MAP_BYTES;

    MemcpyBanked(tiles, map, MAP_BYTES, TITLE_BANK);
    MemcpyBanked(attrs, map + MAP_BYTES, MAP_BYTES, TITLE_BANK);
    for (row = 0; row != sizeof(title_menu_rows); ++row) {
        offset = title_menu_rows[row] * SCREEN_WIDTH + TITLE_MENU_X;
        variant = base + (row == cursor);
        if (row == 1u && !can_resume) variant += 2u;
        strip = menus + variant * MENU_STRIP_BYTES;
        MemcpyBanked(tiles + offset, strip, TITLE_MENU_WIDTH, TITLE_BANK);
        MemcpyBanked(attrs + offset, strip + TITLE_MENU_WIDTH, TITLE_MENU_WIDTH, TITLE_BANK);
        base += row == 1u ? 4u : 2u;
    }
}
