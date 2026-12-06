#ifndef COLUMNS_SAVE_H
#define COLUMNS_SAVE_H

#include "columns_game.h"

typedef struct {
    uint32_t score;
    uint16_t time, jewels;
    uint8_t level;
    char initials[3];
} Record;

typedef struct {
    Options options;
    uint8_t has_game;
    Game suspended;
    Record records[GAME_MODES][COLOR_CHOICES][SCORE_ROWS];
    char initials[3];
} SavedData;

extern __at(SAVE_WRAM) SavedData saved;

void save_load(void) BANKED;
void save_write(void) BANKED;
uint8_t record_place(void) BANKED;
void record_add(uint8_t position, const char *initials) BANKED;

#endif
