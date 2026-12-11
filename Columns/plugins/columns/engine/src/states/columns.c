#pragma bank 255

#include <gb/gb.h>
#include <gb/cgb.h>
#include <string.h>
#include "interrupts.h"
#include "columns_media.h"
#include "columns_wram.h"

#define TITLE_ROWS 4u
#define OPTION_ROWS 9u

__at(VIEW_WRAM) Interface view;
typedef char interface_must_fit_wram[(sizeof(Interface) <= RENDER_WRAM - VIEW_WRAM) ? 1 : -1];

static __at(INPUT_WRAM) volatile struct {
    uint8_t held, pressed, previous_direction, repeat, down_repeat, frame;
    uint16_t seed;
    uint8_t elapsed_frames;
} input_state;

static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";

static void change_screen(uint8_t screen) {
    view.screen = screen;
    view.cursor = 0;
    if (screen == BOARD) {
        input_state.previous_direction = 0;
        input_state.repeat = input_state.down_repeat = 0;
    }
    game_sound(SELECT_SOUND);
}

static void suspend_game(void) {
    saved.suspended = game;
    saved.has_game = 1;
    save_write();
}

static void new_game(void) {
    saved.options = view.options;
    game_new(&view.options, input_state.seed);
    suspend_game();
    change_screen(BOARD);
}

static void game_ended(void) {
    saved.has_game = 0;
    save_write();
    view.rank = record_place();
    view.editing = view.rank < SCORE_ROWS;
    memcpy(view.initials, saved.initials, 3);
    view.screen = RESULTS;
    view.cursor = 0;
}

static uint8_t cycle(uint8_t value, int8_t delta, uint8_t min, uint8_t max) {
    if (delta > 0) return (value == max) ? min : value + 1u;
    return (value == min) ? max : value - 1u;
}

static uint8_t navigate(uint8_t input, uint8_t rows) {
    if (!(input & (J_UP | J_DOWN))) return 0;
    view.cursor = cycle(view.cursor, (input & J_DOWN) ? 1 : -1, 0, rows - 1u);
    game_sound(MOVE_SOUND);
    return 1;
}

static uint8_t title_input(uint8_t pressed) {
    if (navigate(pressed, TITLE_ROWS)) {
        if (view.cursor == 1u && !saved.has_game) view.cursor = (pressed & J_DOWN) ? 2 : 0;
        return 1;
    }
    if (!(pressed & (J_A | J_START))) return 0;

    switch (view.cursor) {
        case 0:
            view.options = saved.options;
            change_screen(OPTIONS);
            break;
        case 1:
            if (!saved.has_game) return 0;
            game = saved.suspended;
            view.options = game.rules;
            change_screen(BOARD);
            break;
        case 2:
            view.record_mode = saved.options.mode;
            view.record_colors = saved.options.colors;
            change_screen(RECORDS);
            break;
        case 3:
            change_screen(CONTROLS);
            break;
    }
    return 1;
}

static uint8_t options_input(uint8_t pressed) {
    Options *options = &view.options;
    int8_t delta = (pressed & (J_RIGHT | J_A)) ? 1 : -1;
    if (pressed & J_B) { change_screen(TITLE); return 1; }
    if (pressed & J_START || (view.cursor == OPTION_ROWS - 1u && (pressed & J_A))) {
        new_game();
        return 1;
    }
    if (navigate(pressed, OPTION_ROWS)) return 1;
    if (!(pressed & (J_LEFT | J_RIGHT | J_A))) return 0;

    switch (view.cursor) {
        case 0:
            options->mode = cycle(options->mode, delta, STANDARD, TIME_ATTACK);
            break;
        case 1: options->colors = cycle(options->colors, delta, MIN_COLORS, MIN_COLORS + COLOR_CHOICES - 1u); break;
        case 2: options->level = cycle(options->level, delta, 1, MAX_LEVEL); break;
        case 3: options->height = cycle(START_HEIGHT(*options), delta,
                                      options->mode == FLASH ? FLASH_MIN_HEIGHT : 0, MAX_HEIGHT); break;
        case 4: options->ghost ^= 1u; break;
        case 5: options->backdrop = cycle(options->backdrop, delta, TEMPLE, SCENES); break;
        case 6: options->sound ^= SOUND_ENABLED; break;
        case 7:
            options->sound = (options->sound & SOUND_ENABLED)
                | (cycle(MUSIC_SELECTION(*options), delta, TRACK_AUTO, TRACK_OFF) << 1u);
            break;
        default: return 0;
    }
    game_sound(SELECT_SOUND);
    return 1;
}

static uint8_t records_input(uint8_t pressed) {
    if (pressed & J_B) { change_screen(TITLE); return 1; }
    if (pressed & (J_UP | J_DOWN)) {
        view.record_mode = cycle(view.record_mode, (pressed & J_DOWN) ? 1 : -1, STANDARD, TIME_ATTACK);
    } else if (pressed & (J_LEFT | J_RIGHT)) {
        view.record_colors = cycle(view.record_colors, (pressed & J_RIGHT) ? 1 : -1, MIN_COLORS, MIN_COLORS + COLOR_CHOICES - 1u);
    } else {
        return 0;
    }
    game_sound(MOVE_SOUND);
    return 1;
}

static uint8_t results_input(uint8_t pressed) {
    uint8_t letter;
    if (view.editing) {
        if ((pressed & J_START) || ((pressed & J_A) && view.cursor == 2u)) {
            record_add(view.rank, view.initials);
            save_write();
            view.editing = 0;
        } else if (pressed & (J_LEFT | J_RIGHT | J_A)) {
            view.cursor = cycle(view.cursor, (pressed & J_LEFT) ? -1 : 1, 0, 2);
        } else if (pressed & (J_UP | J_DOWN)) {
            letter = 0;
            while (letter < sizeof(alphabet) - 2u && alphabet[letter] != view.initials[view.cursor]) ++letter;
            view.initials[view.cursor] = alphabet[cycle(letter,
                (pressed & J_UP) ? 1 : -1, 0, sizeof(alphabet) - 2u)];
        } else if (pressed & J_B) {
            view.editing = 0;
        } else {
            return 0;
        }
        game_sound(SELECT_SOUND);
        return 1;
    }
    if (pressed & (J_A | J_START)) {
        new_game();
        return 1;
    }
    if (pressed & J_B) { change_screen(TITLE); return 1; }
    return 0;
}

static uint8_t board_input(uint8_t held, uint8_t pressed) {
    uint8_t moves = pressed & (J_A | J_B | J_UP);
    uint8_t direction = (held | pressed) & (J_LEFT | J_RIGHT);
    if (direction == (J_LEFT | J_RIGHT)) direction = 0;

    if (direction != input_state.previous_direction) {
        input_state.previous_direction = direction;
        input_state.repeat = 13;
        moves |= direction;
    } else if (direction && !--input_state.repeat) {
        input_state.repeat = 4;
        moves |= direction;
    }
    if (!((held | pressed) & J_DOWN)) input_state.down_repeat = 0;
    else if (!input_state.down_repeat || !--input_state.down_repeat) { input_state.down_repeat = 4; moves |= J_DOWN; }
    return moves;
}

static uint8_t board_frame(uint8_t held, uint8_t pressed) {
    uint32_t old_score = game.score;
    uint16_t old_time = game.time;
    uint8_t old_phase = game.phase;
    uint8_t old_delay = game.delay;
    uint8_t locked;

    if (pressed & J_START) {
        suspend_game();
        change_screen(PAUSED);
        return 1;
    }

    locked = game_tick(board_input(held, pressed), input_state.elapsed_frames);
    if (locked < CELLS) {
        view_lock(locked, input_state.frame);
        input_state.previous_direction = input_state.down_repeat = 0;
    }
    if (game.phase == ENDED) {
        game_ended();
        return 1;
    }
    if (game.phase == FALLING && game.delay == INTERPIECE_DELAY) {
        suspend_game();
        return REDRAW_ALL;
    }
    /* Motion, rotation and the ghost are all OAM-only on every theme. */
    if (old_phase != game.phase ||
        (game.phase == CLEARING && old_delay > 4u && game.delay <= 4u)) return REDRAW_ALL;
    return old_score != game.score || old_time != game.time ? REDRAW_SCORE_AND_TIME : REDRAW_NONE;
}

static uint8_t update(uint8_t held, uint8_t pressed) {
    switch (view.screen) {
        case TITLE: return title_input(pressed);
        case OPTIONS: return options_input(pressed);
        case RECORDS: return records_input(pressed);
        case CONTROLS:
            if (pressed & J_B) { change_screen(TITLE); return 1; }
            if (pressed & (J_A | J_LEFT | J_RIGHT)) {
                view.cursor ^= 1u;
                game_sound(MOVE_SOUND);
                return 1;
            }
            return 0;
        case BOARD: return board_frame(held, pressed);
        case PAUSED:
            if (pressed & (J_START | J_A)) { change_screen(BOARD); return 1; }
            if (pressed & (J_SELECT | J_B)) { change_screen(TITLE); return 1; }
            return 0;
        case RESULTS: return results_input(pressed);
    }
    return 0;
}

void columns_init(void) BANKED {
    /* The scene loads normally, then the puzzle loop takes over on its first update. */
}

static void sample_buttons(void) NONBANKED {
    uint8_t held = joypad();
    input_state.pressed |= held & ~input_state.held;
    input_state.held = held;
}

void columns_play_loop(void) {
    uint8_t held, pressed, redraw, now, previous_screen;

    /* GB Studio initialized its handlers in bank 1. The LCD dispatch list
       and GBDK scratch in our freshly selected bank 2 contain power-on RAM. */
    memset((void *)RUNTIME_WRAM, 0, VIEW_WRAM - RUNTIME_WRAM);
    memset((void *)&input_state, 0, sizeof(input_state));
    input_state.seed = 1;
    memset(&view, 0, sizeof(view));
    IE_REG = VBL_IFLAG;
    IF_REG = 0;
    remove_VBL(VBL_isr);
    add_VBL(sample_buttons);
    enable_interrupts();
    save_load();
    view_init();
    columns_music_init();
    change_screen(TITLE);
    columns_music_update();
    view_present(1, 0);
    input_state.frame = (uint8_t)sys_time;

    for (;;) {
        wait_vbl_done();
        now = (uint8_t)sys_time;
        input_state.elapsed_frames = now - input_state.frame;
        input_state.frame = now;
        input_state.seed += (uint16_t)DIV_REG + 1u;
        CRITICAL {
            held = input_state.held;
            pressed = input_state.pressed;
            input_state.pressed = 0;
        }
        previous_screen = view.screen;
        redraw = update(held, pressed);
        columns_music_update();
        view_present(redraw, input_state.frame);
        if (previous_screen == BOARD && view.screen == RESULTS) {
            /* A late rotation/drop sampled during the final save must not
               restart a run or dismiss initials before the results appear. */
            CRITICAL { input_state.pressed = 0; }
        }
    }
}

void columns_update(void) BANKED __naked {
    /* This scene never returns to the suspended GBVM. Switch the bank and
       establish a fresh stack before invoking any more compiled C. */
    __asm
        di
        ld a, #COLUMNS_WRAM_BANK
        ldh (0x70), a
        ld sp, #0xe000
        jp _columns_play_loop
    __endasm;
}
