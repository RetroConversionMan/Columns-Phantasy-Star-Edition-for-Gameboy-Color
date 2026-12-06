#pragma bank 0

#include <gb/gb.h>

void columns_music_tick(void) BANKED;

void columns_music_scanline(void) NONBANKED {
    columns_music_tick();
}

/* The interrupt can preempt a graphics copy. Leave its bank scratch and
 * shadow untouched, and restore the hardware bank before leaving ROM0. */
uint16_t columns_read_score_word(const uint8_t *address, uint8_t bank) NONBANKED {
    uint16_t word;
    rROMB0 = bank;
    word = address[0] | ((uint16_t)address[1] << 8u);
    rROMB0 = CURRENT_BANK;
    return word;
}
