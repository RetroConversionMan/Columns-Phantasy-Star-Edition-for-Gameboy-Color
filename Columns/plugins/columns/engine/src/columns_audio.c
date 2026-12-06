/* Native score interpreter and APU conversion adapted from Phantasy-Star-GBC.
 * See README.md for the pinned source. Score arithmetic wraps at eight bits. */
#pragma bank 15

#include <gb/gb.h>
#include <gb/cgb.h>
#include <string.h>
#include "columns_media.h"
#include "columns_wram.h"

typedef struct {
    uint8_t flags;
    uint16_t address;
} SongHeader;

#include "columns_tracks.inc"

#define FIRST_COMMAND 0x81u
#define LAST_COMMAND 0x94u
#define NO_COMMAND 0x80u
#define MUSIC_ID_MASK 0x1fu
#define MUSIC_LOOP 0x20u
#define EFFECTS_ENABLED 0x40u

typedef struct {
    uint8_t requested, loop, playing, fault;
    uint8_t ram[512]; /* Original score control bytes and 15 channel records. */
    uint16_t tone[3];
    uint8_t volume[4], noise, latch, noise_written;
    uint8_t previous_volume[4], previous_noise, effect_frames;
    volatile uint8_t request, effect_request;
} Score;

static __at(MUSIC_WRAM) Score score;
typedef char score_must_leave_stack[(MUSIC_WRAM + sizeof(Score) <= 0xDF00u) ? 1 : -1];

#define R score.ram
#define CH(n) (R + 14u + 32u * (n))

uint16_t columns_read_score_word(const uint8_t *address, uint8_t bank) NONBANKED;
void columns_music_scanline(void) NONBANKED;

static uint8_t rd(uint16_t addr) {
    if (addr >= SCORE_FIRST && addr < SCORE_END) {
        return (uint8_t)columns_read_score_word(columns_score_bytes + (addr - SCORE_FIRST), SCORE_ROM_BANK);
    }
    score.fault = 10;
    return 0;
}

static uint16_t rw(uint16_t addr) {
    if (addr >= SCORE_FIRST && addr < SCORE_END - 1u) {
        return columns_read_score_word(columns_score_bytes + (addr - SCORE_FIRST), SCORE_ROM_BANK);
    }
    score.fault = 10;
    return 0;
}
static uint16_t cw(const uint8_t *c, uint8_t offset) {
    return c[offset] | ((uint16_t)c[offset + 1u] << 8);
}
static void sw(uint8_t *c, uint8_t offset, uint16_t v) {
    c[offset] = (uint8_t)v;
    c[offset + 1u] = (uint8_t)(v >> 8);
}
static void psg(uint8_t value) {
    uint8_t channel;

    if (value & 128u)
        score.latch = (value >> 4) & 7u;
    channel = score.latch >> 1;
    if (score.latch & 1u)
        score.volume[channel] = value & 15u;
    else if (channel == 3u) {
        score.noise = value & 7u;
        score.noise_written = 1;
    } else if (value & 128u)
        score.tone[channel] = (score.tone[channel] & 0x3f0u) | (value & 15u);
    else
        score.tone[channel] = (score.tone[channel] & 15u) | ((uint16_t)(value & 63u) << 4);
}
static void silence(void) {
    uint8_t i;
    for (i = 0; i != sizeof(silence_commands); ++i)
        psg(silence_commands[i]);
}
static void clear_control(void) {
    memset(R + 3, 0, 11);
}
static void reset_driver(void) {
    uint8_t i;
    clear_control();
    for (i = 0; i < 15u; ++i) {
        CH(i)[0] = 0;
        CH(i)[24] = CH(i)[25] = CH(i)[26] = 0;
    }
    silence();
}
static void volume(uint8_t *c) {
    psg((uint8_t)(((c[8] & 15u) | c[1]) + 16u));
}
static void tone(uint8_t control, uint16_t frequency) {
    /* LABEL8812 preserves the source's odd high-byte OR/rotate representation. */
    uint8_t v = (uint8_t)((frequency & 0xf0u) | (frequency >> 8));
    psg((uint8_t)((frequency & 15u) | control));
    psg((uint8_t)((v >> 4) | (v << 4)));
}
static void acknowledge(void) {
    R[4] = 0x80;
}
static void resume(void) {
    uint8_t i;
    silence();
    R[2] = R[5];
    R[10] = 0x80;
    R[11] = 10;
    CH(6)[0] |= 4;
    for (i = 0; i < 6u; ++i) {
        CH(i)[23] = CH(i)[8];
        CH(i)[8] = 9;
    }
    acknowledge();
}
static void fade_begin(void) {
    R[10] = 3;
    if (!(R[2] & 128u))
        CH(6)[0] = 0;
    psg(0xff);
    CH(14)[0] = 0;
    acknowledge();
}
/* Some cues use the driver's overlay channels (flags bit 7). Each
 * selection has its own clean score state, including those cues. */
static void command(uint8_t cmd) {
    const SongHeader *song;
    uint8_t count, i, j, first;
    uint16_t address;

    if (cmd == NO_COMMAND)
        return;
    if (cmd < FIRST_COMMAND || cmd > LAST_COMMAND) {
        score.fault = 2;
        return;
    }
    song = &songs[cmd - FIRST_COMMAND];
    R[5] = R[2] & 127u;
    R[1] = R[2] = song->flags;
    if (R[10] & 128u) {
        for (i = 0; i < 6u; ++i)
            CH(i)[8] = CH(i)[23];
    }
    clear_control();
    silence();
    first = 10;
    if (!(song->flags & 128u)) {
        reset_driver();
        first = 3;
    }
    address = song->address;
    count = rd(address++);
    if (first + count > 15u) {
        score.fault = 2;
        return;
    }
    for (i = 0; i < count; ++i) {
        uint8_t *c = CH(first + i);
        for (j = 0; j < 9u; ++j)
            c[j] = rd(address++);
        c[9] = 32;
        c[10] = 1;
        c[11] = c[12] = c[13] = 0;
        volume(c);
    }
    acknowledge();
}
static void tempo(void) {
    uint8_t i, first, count;
    if (!R[1] || --R[1])
        return;
    R[1] = R[2] & 127u;
    first = (R[2] & 128u) ? 0 : 10;
    count = (R[2] & 128u) ? 7 : 5;
    for (i = 0; i < count; ++i)
        ++CH(first + i)[10];
}
static void fade(void) {
    uint8_t i, first, count, v;
    if (!R[10] || --R[11])
        return;
    if (R[10] & 128u) {
        R[11] = 10;
        if (++R[10] == 0x8bu) {
            R[10] = 0;
            CH(6)[0] &= 0xfb;
            return;
        }
        for (i = 0; i < 6u; ++i) {
            v = CH(i)[8] - 1u;
            if (!(v & 128u) && v >= CH(i)[23])
                CH(i)[8] = v;
        }
        return;
    }
    R[11] = R[9];
    if (++R[10] == 12u) {
        R[10] = 0;
        if (R[2] == 0x7fu)
            command(0x85);
        else if (!(R[2] & 128u))
            reset_driver();
        else if (R[6])
            resume();
        return;
    }
    first = (R[2] & 128u) ? 10 : 0;
    count = (R[2] & 128u) ? 4 : 6;
    for (i = 0; i < count; ++i) {
        v = CH(first + i)[8] + 1u;
        if (v != 16u)
            CH(first + i)[8] = v;
    }
}
static void finish_channel(uint8_t *c) {
    CH(9)[0] &= 0xfb;
    R[8] = 0;
    c[0] = 0;
    psg(c[1] + 31u);
    psg(0xe5);
    if (CH(4)[0] & 128u) {
        tone(CH(4)[1], cw(CH(4), 14));
        CH(4)[0] &= 0xfb;
    }
    CH(12)[0] &= 0xfb;
    CH(14)[0] &= 0xfb;
    CH(6)[0] &= 0xfb;
    if (CH(5)[0] & 128u) {
        tone(CH(5)[1], cw(CH(5), 14));
        CH(5)[0] &= 0xfb;
    }
    CH(13)[0] &= 0xfb;
}
/* Return0 terminates this channel update; return1 continues reading score. */
static uint8_t score_command(uint8_t *c, uint8_t op, uint16_t *pointer) {
    uint16_t p = *pointer, target;
    uint8_t v = rd(p), slot;
    switch (op) {
    case 0xee:
        c[2] += v;
        break;
    case 0xef:
    case 0xfe:
    case 0xff:
        if (R[10] & 128u)
            c[23] = (c[23] + v) & 15u;
        else {
            c[8] = (c[8] + v) & 15u;
            volume(c);
        }
        break;
    case 0xf0:
        if (v == 1)
            c[7] |= 3;
        else
            c[7] &= 0xfc;
        break;
    case 0xf1:
        R[9] = R[11] = v;
        fade_begin();
        break;
    case 0xf2:
        finish_channel(c);
        return 0;
    case 0xf3:
        psg(v | 0xe0u);
        if ((v & 3u) == 3u)
            c[0] &= 0xbf;
        else
            c[0] |= 64;
        break;
    case 0xf4:
        c[6] = v;
        break;
    case 0xf5:
        if (v != 0x80u)
            c[7] = v;
        ++p;
        break;
    case 0xf6:
        p = rw(p) - 1u;
        break;
    case 0xf7:
        slot = 24u + v;
        if (slot >= 32u) {
            score.fault = 3;
            return 0;
        }
        ++p;
        if (!c[slot])
            c[slot] = rd(p);
        ++p;
        if (--c[slot])
            p = rw(p) - 1u;
        else
            ++p;
        break;
    case 0xf8:
        target = rw(p);
        ++p;
        --c[9];
        slot = c[9];
        --c[9];
        if (!slot || slot >= 32u) {
            score.fault = 4;
            return 0;
        }
        c[slot] = (uint8_t)(p >> 8);
        c[slot - 1] = (uint8_t)p;
        p = target - 1u;
        break;
    case 0xf9:
        if (c[9] > 30u) {
            score.fault = 5;
            return 0;
        }
        p = cw(c, c[9]);
        c[9] += 2;
        break;
    case 0xfa:
        c[2] = v;
        break;
    case 0xfb:
        c[5] += v;
        ++p;
        break;
    case 0xfc:
        if (v == 1) {
            c[0] |= 32;
            if (c[8])
                c[8] -= 2;
        } else {
            c[0] &= 0xdf;
            if (c[8])
                c[8] += 2;
        }
        break;
    case 0xfd:
        if (v == 1)
            c[0] |= 8;
        else
            c[0] &= 0xf7;
        break;
    default:
        score.fault = 6;
        return 0;
    }
    *pointer = p + 1u;
    return 1;
}
static void new_duration(uint8_t *c, uint8_t value, uint16_t pointer) {
    /* multiplier0 means256 source additions, yielding0 in an8bit accumulator. */
    c[10] = c[21] = (uint8_t)(value * c[2]);
    c[12] = c[13] = c[11] = c[19] = c[20] = 0;
    sw(c, 3, pointer);
}
static void drum(uint8_t *c, uint8_t v) {
    uint8_t instrument, attenuation;
    if (v & 8u) {
        instrument = 2;
        attenuation = 4;
    } else if (v & 34u) {
        instrument = (v & 1u) ? 4 : 3;
        attenuation = 5;
    } else if (v & 5u) {
        instrument = 1;
        attenuation = 6;
    } else {
        c[7] = 0;
        psg(0xff);
        return;
    }
    if (v & 4u)
        attenuation -= 2;
    c[7] = instrument;
    c[8] = attenuation;
}
static uint8_t next_note(uint8_t *c, uint8_t rhythm) {
    uint16_t p = cw(c, 3), frequency;
    uint8_t v, n, guard = 0;
    while (++guard) {
        v = rd(p++);
        if (v >= 0xe0u) {
            if (!score_command(c, v, &p))
                return 0;
            continue;
        }
        if (rhythm) {
            if (v & 128u) {
                drum(c, v);
                v = rd(p++);
                if (v & 128u) {
                    --p;
                    v = c[21];
                    c[12] = c[13] = c[11] = c[19] = c[20] = 0;
                    c[10] = v;
                    sw(c, 3, p);
                    return 1;
                }
            }
            new_duration(c, v, p);
            return 1;
        }
        if (c[0] & 8u) {
            frequency = ((uint16_t)v << 8) | rd(p++);
            frequency += (int8_t)c[5];
            sw(c, 14, frequency);
        } else if (v >= 128u) {
            n = v - 128u;
            if (n)
                n += c[5];
            sw(c, 14, rw(0x8874u + (uint16_t)n * 2u));
        } else {
            new_duration(c, v, p);
            return 1;
        }
        if (c[0] & 32u) {
            c[18] = c[17] = rd(p++);
            if (!(c[0] & 8u))
                c[17] = rd(p++);
            v = rd(p++);
        } else {
            v = rd(p);
            if (v & 128u) {
                c[10] = c[21];
                c[12] = c[13] = c[11] = c[19] = c[20] = 0;
                sw(c, 3, p);
                return 1;
            }
            ++p;
        }
        new_duration(c, v, p);
        return 1;
    }
    score.fault = 7;
    return 0;
}
static uint8_t envelope(uint8_t *c, uint8_t *value) {
    uint16_t base = rw(0xa877u + (uint16_t)(c[7] - 1u) * 2u);
    uint8_t v, guard = 0;
    while (++guard) {
        v = rd(base + c[12]);
        if (!(v & 128u)) {
            ++c[12];
            v += c[8];
            *value = (v & 16u) ? 15 : v;
            return 1;
        }
        if (v == 0x82u) {
            c[19] = 31;
            psg(c[1] + 31u);
            return 0;
        }
        if (v == 0x81u) {
            c[19] = 255;
            return 0;
        }
        c[12] = (v == 0x80u) ? 0 : rd(base + c[12] + 1u);
    }
    score.fault = 8;
    return 0;
}
static uint8_t modulation(uint8_t *c, uint16_t *frequency) {
    uint16_t base = rw(0xa916u + (uint16_t)(c[6] - 1u) * 2u);
    uint8_t v, guard = 0;
    while (++guard) {
        v = rd(base + c[13]);
        if (!(v & 128u)) {
            ++c[13];
            c[16] = v;
            *frequency += v;
            return 1;
        }
        if (v == 0x83u)
            c[13] = rd(base + c[13] + 1u);
        else if (v == 0x80u)
            c[13] = 0;
        else {
            c[20] = 255;
            return 0;
        }
    }
    score.fault = 9;
    return 0;
}
static void update_channel(uint8_t *c, uint8_t rhythm) {
    uint8_t v, delta;
    uint16_t frequency;
    ++c[11];
    delta = c[10] - c[11];
    if (!delta) {
        if (!next_note(c, rhythm))
            return;
        delta = 128;
    }
    if (rhythm) {
        if ((c[0] & 4u) || (c[19] & 16u) || ((uint8_t)(c[7] - 1u) & 128u))
            return;
        if (envelope(c, &v))
            psg(v | 0xf0u);
        return;
    }
    R[12] = delta;
    if (delta != 128u && (c[0] & 32u)) {
        R[12] = 128;
        sw(c, 14, cw(c, 14) + (int8_t)c[18]);
    }
    if ((c[0] & 4u) || c[19] == 31u)
        return;
    if (c[19] != 255u && !((uint8_t)(c[7] - 1u) & 128u)) {
        if (!envelope(c, &v))
            return;
        psg((uint8_t)((v | c[1]) + 16u));
    }
    if (!(R[12] & 128u) && (c[20] & 128u))
        return;
    if (!(R[12] & 128u) && ((uint8_t)(c[6] - 1u) & 128u))
        return;
    frequency = cw(c, 14);
    if (!((uint8_t)(c[6] - 1u) & 128u) && !modulation(c, &frequency))
        return;
    if (!(c[0] & 64u))
        tone(c[1] == 0xe0u ? 0xc0u : c[1], frequency);
}

/* Native hardware adapter. Keep original PSG state separately: the two chips
 * have different attenuation resolution, noise polynomials and phase behavior. */
static uint16_t gb_period(uint16_t divider, uint8_t wave) {
    return audio_apu_period[wave ? 1 : 0][divider & 1023u];
}
static uint8_t gb_volume(uint8_t attenuation) {
    static const uint8_t levels[16] = {15, 12, 9, 8, 6, 5, 4, 3, 2, 2, 2, 1, 1, 1, 1, 0};
    return levels[attenuation & 15u];
}
static uint8_t gb_noise(uint8_t control, uint16_t tone2) {
    uint8_t period = control & 3u;
    return ((period == 3u) ? audio_apu_noise[tone2 & 1023u] : audio_apu_fixed_noise[period]) |
           ((control & 4u) ? 0u : 8u);
}
static void apu(void) {
    uint8_t i, v, n, changed;
    uint16_t frequency;
    uint8_t effect = score.effect_frames;
    if (effect)
        --score.effect_frames;
    for (i = 0; i < 3u; ++i) {
        /* Columns effects temporarily own pulse 2. Resume its current music note
           after the envelope, even if the music volume did not change. */
        if (i == 1u && effect)
            continue;
        v = score.tone[i] ? gb_volume(score.volume[i]) : 0;
        frequency = gb_period(score.tone[i], i == 2u);
        changed = (v != score.previous_volume[i]);
        if (i == 0) {
            if (changed)
                NR12_REG = v << 4;
            NR13_REG = (uint8_t)frequency;
            NR14_REG = (frequency >> 8) | (changed ? 128u : 0u);
        } else if (i == 1) {
            if (changed)
                NR22_REG = v << 4;
            NR23_REG = (uint8_t)frequency;
            NR24_REG = (frequency >> 8) | (changed ? 128u : 0u);
        } else {
            if (changed) {
                NR30_REG = 0;
                for (n = 0; n < 16u; ++n)
                    _AUD3WAVERAM[n] = n < 8u ? ((8u + v / 2u) * 17u) : ((8u - (v + 1u) / 2u) * 17u);
                NR30_REG = 128;
                NR32_REG = v ? 32 : 0;
            }
            NR33_REG = (uint8_t)frequency;
            NR34_REG = (frequency >> 8) | (changed ? 128u : 0u);
        }
        score.previous_volume[i] = v;
    }
    v = gb_volume(score.volume[3]);
    n = gb_noise(score.noise, score.tone[2]);
    changed = (v != score.previous_volume[3] || n != score.previous_noise || score.noise_written);
    if (changed) {
        NR42_REG = v << 4;
        NR43_REG = n;
        NR44_REG = 128;
    }
    score.previous_volume[3] = v;
    score.previous_noise = n;
    score.noise_written = 0;
}

static void start_score(uint8_t id) {
    memset(R, 0, sizeof(score.ram));
    memset(score.tone, 0, sizeof(score.tone));
    memset(score.volume, 15, sizeof(score.volume));
    score.latch = score.noise = score.noise_written = score.fault = 0;
    reset_driver();
    R[4] = id ? track_commands[id - 1u] : NO_COMMAND;
    score.playing = id != 0;
}

static void step_score(void) {
    uint8_t i, first, last, rhythm, active = 0;
    tempo();
    fade();
    command(R[4]);
    first = (R[2] & 128u) ? 7u : 3u;
    last = (R[2] & 128u) ? 15u : 10u;
    rhythm = (R[2] & 128u) ? 14u : 6u;
    for (i = first; i != last; ++i) {
        uint8_t *channel = CH(i);
        if (channel[0] & 128u)
            update_channel(channel, i == rhythm);
    }
    /* Fades and overlay commands can leave a suspended base score in RAM.
     * Only the channels advanced by the driver can keep playback active. */
    first = (R[2] & 128u) ? 7u : 3u;
    for (i = first; i != ((R[2] & 128u) ? 15u : 10u); ++i)
        active |= CH(i)[0];
    if (score.fault || !(active & 128u)) {
        silence();
        score.playing = 0;
    }
}

/* Levels 1–12 use the same order as the scene artwork. */
static const uint8_t music_by_level[MAX_LEVEL] = {5, 3, 13, 7, 15, 6, 11, 9, 14, 12, 16, 17};

static void start_effect(uint8_t sound) {
    static const uint16_t pitch[] = {0, 1575, 1800, 960, 1910, 1720, 1280};
    static const uint8_t volume[] = {0, 0x41, 0x61, 0x82, 0xa3, 0x71, 0x93};
    /* GBC envelope steps run at 64 Hz. Give each effect its full decay. */
    static const uint8_t frames[] = {0, 5, 7, 16, 29, 8, 26};
    score.effect_frames = frames[sound];
    score.previous_volume[1] = 255;
    NR21_REG = 0x86;
    NR22_REG = volume[sound];
    NR23_REG = (uint8_t)pitch[sound];
    NR24_REG = 0x80u | (uint8_t)(pitch[sound] >> 8u);
}

void columns_music_tick(void) BANKED {
    uint8_t request = score.request;
    uint8_t id = request & MUSIC_ID_MASK;
    uint8_t loop = (request & MUSIC_LOOP) != 0;
    uint8_t effect = score.effect_request;
    score.effect_request = QUIET;

    if (!(request & EFFECTS_ENABLED))
        score.effect_frames = 0;
    else if (effect != QUIET)
        start_effect(effect);

    if (id != score.requested || loop != score.loop) {
        score.requested = id;
        score.loop = loop;
        start_score(id);
    } else if (id && loop && !score.playing && !score.fault) {
        start_score(id);
    }

    if (score.playing)
        step_score();
    apu();
}

void columns_music_init(void) BANKED {
    memset(&score, 0, sizeof(score));
    NR52_REG = 0;
    NR52_REG = 0x80;
    NR50_REG = 0x77;
    NR51_REG = 0xff;
    NR10_REG = 0;
    NR11_REG = NR21_REG = 0x80;
    memset(score.previous_volume, 255, sizeof(score.previous_volume));
    score.previous_noise = 255;
    start_score(0);
    apu();

    /* Clock the score once per display frame, outside the VBlank graphics window. */
    CRITICAL {
        add_LCD(columns_music_scanline);
        LYC_REG = 8u;
        STAT_REG = STATF_LYC;
        IF_REG &= (uint8_t)~LCD_IFLAG;
        IE_REG |= LCD_IFLAG;
    }
}

void columns_music_update(void) BANKED {
    const Options *options = (view.screen == OPTIONS) ? &view.options : &saved.options;
    uint8_t id = MUSIC_SELECTION(*options), loop = 1;

    if (!(options->sound & SOUND_ENABLED)) {
        score.request = 0;
        return;
    } else if (id >= TRACK_OFF) {
        id = 0;
    } else if (id == TRACK_AUTO) {
        if (view.screen == BOARD || view.screen == PAUSED)
            id = music_by_level[game.level - 1u];
        else if (view.screen == RESULTS) {
            id = game.result == STACK_FULL ? 18 : 19;
            loop = 0;
        } else
            id = 1;
    }

    score.request = id | (loop ? MUSIC_LOOP : 0u) | EFFECTS_ENABLED;
}

void game_sound(uint8_t sound) BANKED {
    uint8_t enabled = view.screen == OPTIONS ? view.options.sound : saved.options.sound;
    if ((enabled & SOUND_ENABLED) && sound != QUIET)
        score.effect_request = sound;
}
