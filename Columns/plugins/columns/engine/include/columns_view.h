#ifndef COLUMNS_VIEW_H
#define COLUMNS_VIEW_H

#include "columns_save.h"

enum Screen { TITLE, OPTIONS, RECORDS, CONTROLS, BOARD, PAUSED, RESULTS };
enum Redraw { REDRAW_NONE, REDRAW_ALL, REDRAW_SCORE_AND_TIME };

typedef struct {
    uint8_t screen, cursor, record_mode, record_colors, rank, editing;
    Options options;
    char initials[3];
} Interface;

extern __at(VIEW_WRAM) Interface view;

void view_init(void) BANKED;
void view_lock(uint8_t cell, uint8_t frame) BANKED;
void view_present(uint8_t redraw, uint8_t frame) BANKED;

#endif
