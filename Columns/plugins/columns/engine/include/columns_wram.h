#ifndef COLUMNS_WRAM_H
#define COLUMNS_WRAM_H

/* After the scene starts, the puzzle owns switchable CGB WRAM bank 2.
   Bank 1 still holds GB Studio's runtime. The puzzle stack starts at $E000. */
#define GAME_WRAM 0xD000
#define SAVE_WRAM 0xD100
#define MAP_WRAM 0xD500
/* Leave $DAA0-$DBFF available to the GBDK bank-call and tile-map helpers. */
#define RUNTIME_WRAM 0xDAA0
#define VIEW_WRAM 0xDC00
#define RENDER_WRAM 0xDC20
#define INPUT_WRAM 0xDC40
#define SAVE_STATUS_WRAM 0xDC60
#define MUSIC_WRAM 0xDC80
#define COLUMNS_WRAM_BANK 2

#endif
