#pragma bank 255

#include <gb/cgb.h>
#include "bankdata.h"
#include "columns_media.h"

#define MAP_BYTES 360u
#define PALETTE_BYTES 8u
#define SCENE_PALETTE 7u

typedef struct {
    uint8_t bank;
    const uint8_t *data;
    uint16_t tiles;
} Backdrop;
#include "columns_backdrops.inc"

void columns_backdrop_load(uint8_t level) BANKED {
    const Backdrop *scene = &backdrops[level - 1u];
    const uint8_t *data = scene->data + PALETTE_BYTES + 2u * MAP_BYTES;
    uint16_t palette[4];

    MemcpyBanked(palette, scene->data, sizeof(palette), scene->bank);
    set_bkg_palette(SCENE_PALETTE, 1, palette);
    VBK_REG = 1;
    if (scene->tiles > 128u) {
        SetBankedBkgData(0, 128, data, scene->bank);
        SetBankedBkgData(128, scene->tiles - 128u, data + 128u * 16u, scene->bank);
    } else {
        SetBankedBkgData(0, scene->tiles, data, scene->bank);
    }
    VBK_REG = 0;
}

void columns_backdrop_map(uint8_t level, uint8_t *tiles, uint8_t *attrs) BANKED {
    const Backdrop *scene = &backdrops[level - 1u];
    MemcpyBanked(tiles, scene->data + PALETTE_BYTES, MAP_BYTES, scene->bank);
    MemcpyBanked(attrs, scene->data + PALETTE_BYTES + MAP_BYTES, MAP_BYTES, scene->bank);
}
