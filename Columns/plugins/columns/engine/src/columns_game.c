/* Gameplay adapted from Columns by J.C. Fields (2020), under the MIT license. */
#pragma bank 255

#include <gb/gb.h>
#include <string.h>
#include "columns_game.h"
#include "columns_wram.h"

#define FLASH_CELL ((ROWS - 1u) * COLS + COLS / 2u)
#define ROW_END ((int8_t)(ROWS - PIECE_SIZE))

__at(GAME_WRAM) Game game;
typedef char game_must_fit_wram[(sizeof(Game) <= SAVE_WRAM - GAME_WRAM) ? 1 : -1];

static const uint8_t fall_intervals[MAX_LEVEL] = {
    52, 47, 43, 39, 34, 30, 26, 21, 17, 13, 8, 4
};
static const int8_t direction_x[4] = { 1, 0, 1, -1 };
static const int8_t direction_y[4] = { 0, 1, 1, 1 };

static uint16_t random_word(void) {
    /* Xorshift16. Mix the full saved state on every draw, so neighboring
       jewels don't inherit seven of the same bits from the previous draw. */
    uint16_t n = game.random;
    n ^= n << 7u;
    n ^= n >> 9u;
    n ^= n << 8u;
    game.random = n;
    return n;
}

static uint8_t random_color(void) {
    return RUBY + (uint8_t)(random_word() >> 8u) % game.rules.colors;
}

static void make_piece(Piece *piece, uint8_t allow_magic) {
    uint8_t i;
    if (allow_magic && random_word() <= 328u) {
        for (i = 0; i != PIECE_SIZE; ++i) piece->gems[i] = MAGIC;
    } else {
        for (i = 0; i != PIECE_SIZE; ++i) piece->gems[i] = random_color();
    }
}

static uint8_t jewel_at(int8_t x, int8_t y) {
    if ((uint8_t)x >= COLS || (uint8_t)y >= ROWS) return EMPTY;
    return game.well[(uint8_t)y * COLS + (uint8_t)x];
}

static uint8_t fits(int8_t x, int8_t y) {
    uint8_t i;
    if ((uint8_t)x >= COLS || y > ROW_END) return 0;
    for (i = 0; i != PIECE_SIZE; ++i) {
        if (jewel_at(x, y + i)) return 0;
    }
    return 1;
}

static int8_t landing(void) {
    uint8_t i = (uint8_t)game.x;
    int8_t y;
    for (y = 0; y != ROWS && !game.well[i]; ++y) i += COLS;
    return y - PIECE_SIZE;
}

int8_t game_bottom(void) BANKED {
    return landing();
}

uint8_t game_interval(void) BANKED {
    return fall_intervals[game.level - 1u];
}

static void add_score(uint32_t points) {
    game.score += points;
    if (game.score > MAX_SCORE) game.score = MAX_SCORE;
}

static void finish(uint8_t result) {
    game.result = result;
    game.phase = ENDED;
    game_sound(END_SOUND);
}

static uint8_t scan_matches(uint8_t magic) {
    uint8_t i, j, gem, direction, count = 0;
    int8_t x, y, dx, dy;

    memset(game.marked, 0, CELLS);
    for (y = 0; y != ROWS; ++y) {
        for (x = 0; x != COLS; ++x) {
            i = (uint8_t)y * COLS + (uint8_t)x;
            gem = game.well[i];
            if (!gem) continue;
            if (gem == magic || gem == MAGIC) game.marked[i] = 1;
            for (direction = 0; direction != 4; ++direction) {
                dx = direction_x[direction];
                dy = direction_y[direction];
                if (jewel_at(x + dx, y + dy) == gem &&
                    jewel_at(x + dx + dx, y + dy + dy) == gem) {
                    j = (uint8_t)(dy * COLS + dx);
                    game.marked[i] = game.marked[i + j] = game.marked[i + j + j] = 1;
                }
            }
        }
    }
    for (i = 0; i != CELLS; ++i) count += game.marked[i];
    return count;
}

static void collapse(void) {
    uint8_t x, gem;
    int8_t source, dest;

    for (x = 0; x != COLS; ++x) {
        dest = ROWS - 1u;
        for (source = ROWS - 1u; source >= 0; --source) {
            gem = game.well[(uint8_t)source * COLS + x];
            if (gem) game.well[(uint8_t)dest-- * COLS + x] = gem;
        }
        while (dest >= 0) game.well[(uint8_t)dest-- * COLS + x] = EMPTY;
    }
}

static uint16_t threshold(uint8_t level) {
    uint16_t count = (level - game.rules.level + 1u) * 50u;
    if (game.rules.mode == STANDARD) count += 5u * level * (level - 1u);
    return count;
}

uint8_t game_progress(void) BANKED {
    uint16_t start, end;
    if (game.level == MAX_LEVEL) return 8;
    start = game.level == game.rules.level ? 0 : threshold(game.level - 1u);
    end = threshold(game.level);
    if (game.jewels >= end) return 8;
    if (game.jewels <= start) return 0;
    return (uint8_t)(((game.jewels - start) * 8u) / (end - start));
}

static void next_level(void) {
    if (game.level < MAX_LEVEL && game.jewels >= threshold(game.level)) ++game.level;
}

static void spawn(void) {
    game.piece = game.next;
    make_piece(&game.next, game.rules.mode == STANDARD && game.level > 3u && game.time > 300u);
    game.x = COLS / 2u;
    game.y = -(int8_t)PIECE_SIZE;
    game.fall = 0;
    game.phase = FALLING;
    game.delay = INTERPIECE_DELAY;
}

static void resolve(uint8_t magic) {
    uint8_t count = scan_matches(magic);

    if (!count) {
        next_level();
        if (game.target_cleared) finish(TARGET_CLEARED);
        else spawn();
        return;
    }
    if (game.jewels <= UINT16_MAX - count) game.jewels += count;
    else game.jewels = UINT16_MAX;
    ++game.chain;
    game.bonus += (uint32_t)count * 10u * game.level * game.chain;
    add_score((uint32_t)count * 10u * game.level * game.chain);
    if (game.rules.mode == FLASH && game.marked[FLASH_CELL]) game.target_cleared = 1;
    game.phase = CLEARING;
    game.delay = 9;
    game_sound(CLEAR_SOUND);
}

static uint8_t lock_piece(void) {
    uint8_t i, magic = EMPTY;
    if (game.y < 0) {
        finish(STACK_FULL);
        return CELLS;
    }
    i = (uint8_t)game.y * COLS + (uint8_t)game.x;
    game.well[i] = game.piece.gems[0];
    game.well[i + COLS] = game.piece.gems[1];
    game.well[i + 2u * COLS] = game.piece.gems[2];
    /* Keep the previous award readable until the next piece lands. */
    game.chain = 0;
    game.bonus = 0;
    game_sound(LOCK_SOUND);
    if (game.piece.gems[0] == MAGIC) {
        magic = jewel_at(game.x, game.y + PIECE_SIZE);
        if (!magic) {
            game.bonus = 10000;
            add_score(10000);
        }
    }
    resolve(magic);
    return i;
}

static void fill_height(void) {
    uint8_t height = START_HEIGHT(game.rules);
    uint8_t color, tries, x, y;
    uint8_t end = RUBY + game.rules.colors;

    for (y = ROWS - height; y != ROWS; ++y) {
        for (x = 0; x != COLS; ++x) {
            color = random_color();
            for (tries = 0; tries != game.rules.colors; ++tries) {
                if (color == end) color = RUBY;
                if (!(color == jewel_at(x - 1, y) && color == jewel_at(x - 2, y)) &&
                    !(color == jewel_at(x - 1, y - 1) && color == jewel_at(x - 2, y - 2)) &&
                    !(color == jewel_at(x + 1, y - 1) && color == jewel_at(x + 2, y - 2)) &&
                    !(color == jewel_at(x, y - 1) && color == jewel_at(x, y - 2))) break;
                ++color;
            }
            if (tries == game.rules.colors) {
                /* At low color counts a rotation of the rows guarantees a
                   full starting stack with no pre-existing match. */
                uint8_t dy, dx;
                uint8_t alternate = random_color();
                for (dy = ROWS - height; dy != ROWS; ++dy) {
                    for (dx = 0; dx != COLS; ++dx) {
                        game.well[dy * COLS + dx] =
                            RUBY + (alternate - RUBY + dx + (dy & 1u)) % game.rules.colors;
                    }
                }
                return;
            }
            game.well[y * COLS + x] = color;
        }
    }
}

void game_new(const Options *rules, uint16_t seed) BANKED {
    memset(&game, 0, sizeof(game));
    game.rules = *rules;
    game.level = rules->level;
    game.random = seed ? seed : 1u;
    fill_height();
    make_piece(&game.next, 0);
    spawn();
    game.delay = 0;
}

uint8_t game_tick(uint8_t moves, uint8_t elapsed_frames) BANKED {
    uint8_t i, gem, interval, drop;
    int8_t next_x, bottom;

    if (game.phase == ENDED) return CELLS;
    /* A CGB LCD frame is 70224 CPU clocks at 4194304 Hz. */
    game.clock += (elapsed_frames == 1u) ? 4389ul : 4389ul * elapsed_frames;
    while (game.clock >= 262144ul) {
        game.clock -= 262144ul;
        if (game.time != UINT16_MAX) ++game.time;
        if (game.rules.mode == TIME_ATTACK && game.time == TIME_LIMIT) {
            finish(TIME_EXPIRED);
            return CELLS;
        }
    }

    if (game.delay) {
        game.delay = (game.delay > elapsed_frames) ? game.delay - elapsed_frames : 0;
        if (!game.delay && game.phase == CLEARING) {
            for (i = 0; i != CELLS; ++i) {
                if (game.marked[i]) game.well[i] = EMPTY;
            }
            collapse();
            memset(game.marked, 0, CELLS);
            game.phase = SETTLING;
            game.delay = 5;
        } else if (!game.delay && game.phase == SETTLING) {
            resolve(EMPTY);
        }
        return CELLS;
    }

    interval = fall_intervals[game.level - 1u];
    if (moves & (J_LEFT | J_RIGHT)) {
        next_x = game.x + ((moves & J_LEFT) ? -1 : 1);
        if (fits(next_x, game.y) && (game.fall < (interval + 7u) / 8u || fits(next_x, game.y + 1))) {
            game.x = next_x;
            game_sound(MOVE_SOUND);
        }
    }

    if (moves & (J_A | J_UP)) {
        gem = game.piece.gems[2];
        game.piece.gems[2] = game.piece.gems[1];
        game.piece.gems[1] = game.piece.gems[0];
        game.piece.gems[0] = gem;
        game_sound(ROTATE_SOUND);
    }

    if (moves & J_B) {
        bottom = landing();
        drop = bottom - game.y;
        if (drop) add_score((uint16_t)drop * (game.level + 1u) * 2u);
        game.y = bottom;
        return lock_piece();
    } else if (moves & J_DOWN) {
        game.fall = 0;
        if (fits(game.x, game.y + 1)) {
            ++game.y;
            add_score((game.level + 1u) * 2u);
        } else {
            return lock_piece();
        }
    } else if (++game.fall >= interval) {
        game.fall = 0;
        if (fits(game.x, game.y + 1)) ++game.y;
        else return lock_piece();
    } else if (game.fall == 8u && !fits(game.x, game.y + 1)) {
        return lock_piece();
    }
    return CELLS;
}
