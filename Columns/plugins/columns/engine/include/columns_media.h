#ifndef COLUMNS_MEDIA_H
#define COLUMNS_MEDIA_H

#include "columns_view.h"

#define TRACK_AUTO 0u
#define TRACK_COUNT 19u
#define TRACK_OFF (TRACK_COUNT + 1u)
#define SOUND_ENABLED 1u

/* Use spare bits in the existing sound byte to keep cartridge saves compatible. */
#define MUSIC_SELECTION(options) ((options).sound >> 1u)

enum BackdropTheme { TEMPLE, DUSK, SCENES };

void columns_title_load(void) BANKED;
void columns_title_map(uint8_t cursor, uint8_t can_resume, uint8_t *tiles, uint8_t *attrs) BANKED;
void columns_music_init(void) BANKED;
void columns_music_update(void) BANKED;
void columns_backdrop_load(uint8_t level) BANKED;
void columns_backdrop_map(uint8_t level, uint8_t *tiles, uint8_t *attrs) BANKED;

#endif
