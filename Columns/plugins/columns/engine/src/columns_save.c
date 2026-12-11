#pragma bank 255

#include <gb/gb.h>
#include <string.h>
#include "columns_media.h"
#include "columns_wram.h"

#define SAVE_BANK 3u
#define SAVE_BASE ((volatile uint8_t *)0xA000)
#define SLOT_SIZE 0x0800u
#define SAVE_TAG 0xC7u
#define SAVE_VERSION 2u
#define SAVE_VERSION_BEFORE_MEDIA_RESTORE 1u
#define HEADER_SIZE 6u

typedef char save_must_fit_slot[(sizeof(SavedData) + HEADER_SIZE <= SLOT_SIZE) ? 1 : -1];

__at(SAVE_WRAM) SavedData saved;
typedef char save_must_fit_wram[(sizeof(SavedData) <= MAP_WRAM - SAVE_WRAM) ? 1 : -1];
static __at(SAVE_STATUS_WRAM) uint8_t active_slot;
static __at(SAVE_STATUS_WRAM + 1) uint8_t generation;

static uint16_t checksum(volatile const uint8_t *data, uint16_t size) {
    /* Fletcher-16 with end-around carry, including version and generation. */
    uint8_t a = 0, b = 0, value;
    while (size--) {
        value = *data++;
        a += value;
        if (a < value) ++a;
        value = a;
        b += a;
        if (b < value) ++b;
    }
    return (uint16_t)b << 8u | a;
}

static uint8_t valid_options(const volatile Options *o, uint8_t version) {
    return o->mode < GAME_MODES && o->colors >= MIN_COLORS && o->colors < MIN_COLORS + COLOR_CHOICES &&
           o->level && o->level <= MAX_LEVEL && o->height <= MAX_HEIGHT && o->ghost <= 1u &&
           (version == SAVE_VERSION_BEFORE_MEDIA_RESTORE ||
            (o->backdrop <= SCENES && MUSIC_SELECTION(*o) <= TRACK_OFF));
}

/* A valid checksum alone cannot catch a zeroed set of rules written by
   older Retry code, or a 00 -> FF substitution in a Fletcher sum. */
static uint8_t valid_data(const volatile SavedData *data, uint8_t version) {
    const volatile Game *g = &data->suspended;
    uint8_t i;
    if (!valid_options(&data->options, version) || data->has_game > 1u) return 0;
    if (!data->has_game) return 1;
    if (!valid_options(&g->rules, version) || g->level < g->rules.level || g->level > MAX_LEVEL ||
        (uint8_t)g->x >= COLS || g->y < -(int8_t)PIECE_SIZE || g->y > (int8_t)(ROWS - PIECE_SIZE) ||
        g->phase >= ENDED || g->delay > INTERPIECE_DELAY || !g->random ||
        (g->rules.mode == TIME_ATTACK && g->time >= TIME_LIMIT)) return 0;
    for (i = 0; i != PIECE_SIZE; ++i) {
        if (!g->piece.gems[i] || g->piece.gems[i] > MAGIC ||
            !g->next.gems[i] || g->next.gems[i] > MAGIC) return 0;
    }
    for (i = 0; i != CELLS; ++i) {
        if (g->well[i] > MAGIC || g->marked[i] > 1u) return 0;
    }
    return 1;
}

static uint8_t valid(volatile const uint8_t *slot) {
    uint16_t sum;
    if (slot[0] != SAVE_TAG || slot[3] != (uint8_t)~slot[2]) return 0;
    if (slot[1] != SAVE_VERSION && slot[1] != SAVE_VERSION_BEFORE_MEDIA_RESTORE) return 0;
    sum = checksum(slot + 1u, 3u + sizeof(saved));
    return slot[HEADER_SIZE - 2u + sizeof(saved)] == (uint8_t)sum &&
           slot[HEADER_SIZE - 1u + sizeof(saved)] == (uint8_t)(sum >> 8u) &&
           valid_data((const volatile SavedData *)(slot + 4u), slot[1]);
}

static void restore_media(Options *options) {
    uint8_t track = MUSIC_SELECTION(*options);
    if (track > TRACK_COUNT) track = TRACK_AUTO;
    options->backdrop = SCENES;
    options->sound = (track << 1u) | SOUND_ENABLED;
}

void save_load(void) BANKED {
    volatile const uint8_t *slot = SAVE_BASE;
    uint8_t slot0, slot1, restore = 0;
    active_slot = generation = 0;
    ENABLE_RAM_MBC5;
    SWITCH_RAM_MBC5(SAVE_BANK);
    slot0 = valid(slot);
    slot1 = valid(slot + SLOT_SIZE);
    if (slot0 || slot1) {
        if (slot1 && (!slot0 || (int8_t)(slot[SLOT_SIZE + 2u] - slot[2]) > 0)) {
            slot += SLOT_SIZE;
            active_slot = 1;
        }
        generation = slot[2];
        restore = slot[1] == SAVE_VERSION_BEFORE_MEDIA_RESTORE;
        memcpy(&saved, (const void *)(slot + 4u), sizeof(saved));
    } else {
        memset(&saved, 0, sizeof(saved));
        saved.options.colors = 5;
        saved.options.level = 1;
        saved.options.ghost = 1;
        saved.options.backdrop = SCENES;
        saved.options.sound = SOUND_ENABLED;
        memcpy(saved.initials, "AAA", 3);
    }
    DISABLE_RAM_MBC5;
    if (restore) {
        restore_media(&saved.options);
        if (saved.has_game) restore_media(&saved.suspended.rules);
        save_write();
    }
}

void save_write(void) BANKED {
    volatile uint8_t *slot;
    uint16_t sum;
    active_slot ^= 1u;
    ++generation;
    slot = SAVE_BASE + (active_slot ? SLOT_SIZE : 0u);
    ENABLE_RAM_MBC5;
    SWITCH_RAM_MBC5(SAVE_BANK);
    slot[0] = 0;
    slot[1] = SAVE_VERSION;
    slot[2] = generation;
    slot[3] = ~generation;
    memcpy((void *)(slot + 4u), &saved, sizeof(saved));
    sum = checksum(slot + 1u, 3u + sizeof(saved));
    slot[4u + sizeof(saved)] = (uint8_t)sum;
    slot[5u + sizeof(saved)] = (uint8_t)(sum >> 8u);
    slot[0] = SAVE_TAG;
    DISABLE_RAM_MBC5;
}

uint8_t record_place(void) BANKED {
    uint8_t i, mode = game.rules.mode;
    const Record *table = saved.records[mode][game.rules.colors - MIN_COLORS];
    if ((mode == FLASH && game.result != TARGET_CLEARED) ||
        (mode == TIME_ATTACK && game.result != TIME_EXPIRED)) return SCORE_ROWS;

    for (i = 0; i != SCORE_ROWS; ++i, ++table) {
        if (!table->level) break;
        if (mode == FLASH && game.time != table->time) {
            if (game.time < table->time) break;
        } else if (game.score > table->score) {
            break;
        }
    }
    return i;
}

void record_add(uint8_t position, const char *initials) BANKED {
    Record *table = saved.records[game.rules.mode][game.rules.colors - MIN_COLORS];
    uint8_t i;
    for (i = SCORE_ROWS - 1u; i > position; --i) table[i] = table[i - 1u];

    table[position].score = game.score;
    table[position].time = game.time;
    table[position].level = game.level;
    table[position].jewels = game.jewels;
    memcpy(table[position].initials, initials, 3);
    memcpy(saved.initials, initials, 3);
}
