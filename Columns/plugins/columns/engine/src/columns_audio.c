#pragma bank 255

#include <gb/gb.h>
#include <stddef.h>
#include "columns_media.h"

#define AUDIO_WRAM 0xDC80
#define PCM_ROUTES 0x11u
#define KEEP_EFFECTS 0xEEu

typedef struct {
    uint8_t bank;
    uint16_t address, blocks;
} Track;

static const Track tracks[TRACK_COUNT] = {
#include "columns_tracks.inc"
};

typedef struct {
    uint8_t requested, bank, first_bank, loop;
    uint16_t address, first_address, blocks, first_blocks;
    uint8_t low_nibble_pending, packed_sample, routed, next_level;
} PcmStream;

/* The timer's assembly sample reader uses these exact field offsets. */
typedef char pcm_layout_must_match_isr[
    (offsetof(PcmStream, bank) == 1u && offsetof(PcmStream, first_bank) == 2u &&
     offsetof(PcmStream, loop) == 3u && offsetof(PcmStream, address) == 4u &&
     offsetof(PcmStream, first_address) == 6u && offsetof(PcmStream, blocks) == 8u &&
     offsetof(PcmStream, first_blocks) == 10u && offsetof(PcmStream, low_nibble_pending) == 12u &&
     offsetof(PcmStream, packed_sample) == 13u && offsetof(PcmStream, routed) == 14u &&
     offsetof(PcmStream, next_level) == 15u) ? 1 : -1];
__at(AUDIO_WRAM) volatile PcmStream columns_pcm;

/* Levels 1–12 use the same order as the scene artwork. */
static const uint8_t music_by_level[MAX_LEVEL] = { 5, 3, 13, 7, 15, 6, 11, 9, 14, 12, 16, 17 };

void columns_music_init(void) BANKED {
    uint8_t start;
    columns_pcm.requested = columns_pcm.loop = columns_pcm.routed = 0;
    columns_pcm.blocks = columns_pcm.low_nibble_pending = 0;
    columns_pcm.next_level = 0x88;

    /* Reset the duty phase, then let channel 1 enter the high part of its
       75% pulse. Retriggering it at each sample holds that phase and applies
       the envelope level as a DAC value. Channel 2 remains available for SFX. */
    NR52_REG = 0;
    NR52_REG = 0x80;
    NR50_REG = 0x77;
    NR51_REG = 0x22;
    NR10_REG = 0;
    NR11_REG = 0xC0;
    NR12_REG = 0x88;
    NR13_REG = 0;
    NR14_REG = 0x80;
    start = DIV_REG;
    /* About 3 ms lands in the high phase even on emulators without PCM12. */
    while ((PCM12_REG & 0x0Fu) != 8u && (uint8_t)(DIV_REG - start) < 96u) {}
    NR14_REG = 0x80;

    /* Double speed: 524288 Hz / 84 is the packed recordings' sample rate. */
    TAC_REG = 0;
    TMA_REG = TIMA_REG = 172u;
    IF_REG &= (uint8_t)~TIM_IFLAG;
    TAC_REG = 0x05;
    IE_REG |= TIM_IFLAG;
}

static void set_track(uint8_t id, uint8_t loop) {
    const Track *track;
    if (id == columns_pcm.requested && loop == columns_pcm.loop) return;

    CRITICAL {
        columns_pcm.requested = id;
        columns_pcm.loop = loop;
        columns_pcm.low_nibble_pending = 0;
        columns_pcm.next_level = 0x88;
        if (id && id <= TRACK_COUNT) {
            track = &tracks[id - 1u];
            columns_pcm.first_bank = columns_pcm.bank = track->bank;
            columns_pcm.first_address = columns_pcm.address = track->address;
            columns_pcm.first_blocks = columns_pcm.blocks = track->blocks;
            columns_pcm.routed = 1;
            NR51_REG |= PCM_ROUTES;
        } else {
            columns_pcm.blocks = columns_pcm.routed = 0;
            NR51_REG &= KEEP_EFFECTS;
        }
    }
}

void columns_music_update(void) BANKED {
    const Options *options = (view.screen == OPTIONS) ? &view.options : &saved.options;
    uint8_t id = MUSIC_SELECTION(*options);
    uint8_t loop = 1;

    if (!(options->sound & SOUND_ENABLED) || id >= TRACK_OFF) {
        set_track(0, 0);
        return;
    }

    if (id == TRACK_AUTO) {
        if (view.screen == BOARD || view.screen == PAUSED) id = music_by_level[game.level - 1u];
        else if (view.screen == RESULTS) {
            id = game.result == STACK_FULL ? 18 : 19;
            loop = 0;
        } else id = 1;
    }
    set_track(id, loop);
}
