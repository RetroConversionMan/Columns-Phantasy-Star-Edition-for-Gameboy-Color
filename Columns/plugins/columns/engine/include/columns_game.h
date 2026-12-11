#ifndef COLUMNS_GAME_H
#define COLUMNS_GAME_H

#include <gb/gb.h>
#include <stdint.h>
#include "columns_wram.h"

#define COLS 7u
#define ROWS 13u
#define CELLS (COLS * ROWS)
#define PIECE_SIZE 3u
#define MAX_LEVEL 12u
#define GAME_MODES 3u
#define MIN_COLORS 3u
#define COLOR_CHOICES 4u
#define SCORE_ROWS 5u
#define TIME_LIMIT 300u
#define MAX_SCORE 99999999ul
#define MAX_HEIGHT 10u
#define FLASH_MIN_HEIGHT 2u
#define INTERPIECE_DELAY 15u

enum Mode { STANDARD, FLASH, TIME_ATTACK };
enum Jewel { EMPTY, RUBY, SAPPHIRE, AMBER, EMERALD, AMETHYST, CITRINE, MAGIC };
enum Phase { FALLING, CLEARING, SETTLING, ENDED };
enum Result { PLAYING, STACK_FULL, TARGET_CLEARED, TIME_EXPIRED };
enum Sound { QUIET, MOVE_SOUND, ROTATE_SOUND, LOCK_SOUND, CLEAR_SOUND, SELECT_SOUND, END_SOUND };

typedef struct {
    uint8_t mode, colors, level, height, ghost, backdrop, sound;
} Options;

/* Flash has a minimum stack, but browsing it must not change the player's
   chosen height for the other modes. */
#define START_HEIGHT(o) (((o).mode == FLASH && (o).height < FLASH_MIN_HEIGHT) ? FLASH_MIN_HEIGHT : (o).height)

typedef struct {
    uint8_t gems[PIECE_SIZE];
} Piece;

typedef struct {
    uint8_t well[CELLS];
    uint8_t marked[CELLS];
    Options rules;
    Piece piece, next;
    int8_t x, y;
    uint8_t level, phase, delay, fall, chain, result;
    uint8_t target_cleared;
    uint16_t time, jewels, random;
    uint32_t clock, score, bonus;
} Game;

extern __at(GAME_WRAM) Game game;

void game_new(const Options *rules, uint16_t seed) BANKED;
/* Return the top cell of a newly locked piece, or CELLS if none locked. */
uint8_t game_tick(uint8_t moves, uint8_t elapsed_frames) BANKED;
uint8_t game_interval(void) BANKED;
uint8_t game_progress(void) BANKED;
int8_t game_bottom(void) BANKED;
void game_sound(uint8_t sound) BANKED;

#endif
