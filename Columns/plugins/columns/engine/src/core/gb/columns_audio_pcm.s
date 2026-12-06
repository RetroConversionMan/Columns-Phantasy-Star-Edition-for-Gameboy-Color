        .include "global.s"
        .globl _columns_pcm
        .area _HOME

; PcmStream field offsets checked in columns_audio.c, relative to WRAM bank 2.
PCM_BANK        = 1
PCM_FIRST_BANK  = 2
PCM_LOOP        = 3
PCM_ADDRESS     = 4
PCM_FIRST_ADDR  = 6
PCM_BLOCKS      = 8
PCM_FIRST_COUNT = 10
PCM_PENDING     = 12
PCM_PACKED      = 13
PCM_ROUTED      = 14
PCM_LEVEL       = 15

; Timer ISR has already saved AF, HL and DE. Keep BC and the caller's ROM bank.
_columns_pcm_isr::
        ; Output the prepared sample before variable-length bank and track work.
        ld a, (_columns_pcm + PCM_LEVEL)
        ldh (_NR12_REG), a
        ld a, #0x80
        ldh (_NR14_REG), a

        ld a, (_columns_pcm + PCM_PENDING)
        or a
        jr z, pcm_next_byte
        xor a
        ld (_columns_pcm + PCM_PENDING), a
        ld a, (_columns_pcm + PCM_PACKED)
        swap a
        jr pcm_prepare

pcm_next_byte:
        ld hl, #_columns_pcm + PCM_BLOCKS
        ld a, (hl+)
        or (hl)
        jr z, pcm_end

pcm_read:
        ldh a, (__current_bank)
        ld e, a
        ld a, (_columns_pcm + PCM_BANK)
        ld (_rROMB0), a
        ld hl, #_columns_pcm + PCM_ADDRESS
        ld a, (hl+)
        ld h, (hl)
        ld l, a
        ld a, (hl+)
        ld (_columns_pcm + PCM_PACKED), a
        ld a, e
        ld (_rROMB0), a

        bit 7, h
        jr z, pcm_store_pointer
        ld h, #0x40
        ld a, (_columns_pcm + PCM_BANK)
        inc a
        ld (_columns_pcm + PCM_BANK), a

pcm_store_pointer:
        ld a, h
        ld (_columns_pcm + PCM_ADDRESS + 1), a
        ld a, l
        ld (_columns_pcm + PCM_ADDRESS), a
        and #0x0F
        jr nz, pcm_first_nibble
        ; Each track begins on a 16-byte boundary. Count down on block boundaries.
        ld hl, #_columns_pcm + PCM_BLOCKS
        ld a, (hl)
        sub #1
        ld (hl+), a
        jr nc, pcm_first_nibble
        dec (hl)

pcm_first_nibble:
        ld a, #1
        ld (_columns_pcm + PCM_PENDING), a
        ld a, (_columns_pcm + PCM_PACKED)

pcm_prepare:
        and #0xF0
        or #0x08                 ; Keep the DAC on even when the sample is 0.
        ld (_columns_pcm + PCM_LEVEL), a
        ret

pcm_end:
        ld a, (_columns_pcm + PCM_LOOP)
        or a
        jr z, pcm_silent
        ld a, (_columns_pcm + PCM_FIRST_BANK)
        ld (_columns_pcm + PCM_BANK), a
        ld hl, #_columns_pcm + PCM_FIRST_ADDR
        ld a, (hl+)
        ld (_columns_pcm + PCM_ADDRESS), a
        ld a, (hl)
        ld (_columns_pcm + PCM_ADDRESS + 1), a
        ld hl, #_columns_pcm + PCM_FIRST_COUNT
        ld a, (hl+)
        ld (_columns_pcm + PCM_BLOCKS), a
        ld a, (hl)
        ld (_columns_pcm + PCM_BLOCKS + 1), a
        jr pcm_read

pcm_silent:
        ld a, (_columns_pcm + PCM_ROUTED)
        or a
        jr z, pcm_idle_level
        xor a
        ld (_columns_pcm + PCM_ROUTED), a
        ldh a, (_NR51_REG)
        and #0xEE
        ldh (_NR51_REG), a

pcm_idle_level:
        ld a, #0x88
        ld (_columns_pcm + PCM_LEVEL), a
        ret
