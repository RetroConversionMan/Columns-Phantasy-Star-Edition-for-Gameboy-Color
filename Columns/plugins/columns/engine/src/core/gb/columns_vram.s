        .include "global.s"
        .area _HOME

; SDCC passes the VRAM address in DE and the tile or attribute byte in A.
; Called from the main rendering loop with interrupts enabled. Let audio run
; while polling, then prevent an IRQ between the STAT check and the write.
_columns_write_map_byte::
        ld hl, #_STAT_REG
1$:
        di
        bit 1, (hl)
        jr nz, 2$
        ld (de), a
        ei
        ret
2$:
        ei
        jr 1$
