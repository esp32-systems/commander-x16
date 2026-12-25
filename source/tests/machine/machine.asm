; *******************************************************************************************
;
;       Name :      machine.asm
;       Purpose :   Tests of the machine : each puts its results in memory from $5000, to be
;                   compared with the official emulator's (source/scripts/x16compare.py).
;       Date :      24th December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
;
;       Each result is a byte. Each test starts at a multiple of 32 bytes, and has a name in
;       the ";=" lines, for x16compare.py, which also explains the ";!" and ";#" lines.

out     = $20                                   ; Where the next result goes
via1    = $9F00
via2    = $9F10
vera    = $9F20

        .cpu "w65c02"
        * = $1000

        sei
        lda $30                                 ; Which test
        asl
        tax
        jmp (table,x)
table   .word banks,registers,ports,steps,0,0,lines,timers,clock,interrupts,nothing,palette,vectors

test    .macro                                  ; Start of a test : its page
        lda #<($5000 + \1 * 32)
        sta out
        lda #>($5000 + \1 * 32)
        sta out+1
        .endmacro

save    phy                                     ; Add A to the results
        ldy #0
        sta (out),y
        ply
        inc out
        bne +
        inc out+1
+       rts

;= 0 banks : RAM and ROM banks read back, are separate, and the ROM can't be written
banks   .test 0
        ldx #0
-       stx $00                                 ; A different number in each of 64 banks
        stx $A000
        txa
        eor #$FF
        sta $BFFF
        inx
        cpx #64
        bne -
        ldx #0
        ldy #0
-       stx $00
        cpx $A000
        beq +
        iny
+       txa
        eor $BFFF
        cmp #$FF
        beq +
        iny
+       inx
        cpx #64
        bne -
        tya
        jsr save                                ; How many were wrong
        lda $00
        jsr save
        lda #5
        sta $01
        lda $01
        jsr save
        lda $C000                               ; Banks of the ROM
        jsr save
        lda #0
        sta $01
        lda $C000
        jsr save
        lda $FFFC
        jsr save
        eor #$FF
        sta $FFFC
        lda $FFFC
        jsr save
        lda #1
        sta $00
        rts

;! 1 1 : bit 3, 240P, is set at a reset in VERA's source
;! 1 13 : the scroll registers have 4 bits in their top halves
;! 1 15 : and so do these
;! 1 20 :
;! 1 22 :
;= 1 registers : what VERA's registers read after writing all 1s, for each DCSEL
registers
        .test 1
        lda #$80
        sta vera+5                              ; Reset it
        ldx #0
-       bit vera+5
        inx
        bne -
        lda vera+5
        jsr save
        lda vera+9                              ; (Not bit 7, the line)
        and #$7F
        jsr save
        lda vera+10
        jsr save
        lda vera+12
        jsr save
        lda #2
        sta vera+5
        ldx #9
-       lda vera,x
        jsr save
        inx
        cpx #13
        bne -
        lda #$7E                                ; DCSEL 63 : the version
        sta vera+5
        lda vera+9
        jsr save
        stz vera+5
        ldx #$0D                                ; The layers
        lda #$FF
-       sta vera,x
        inx
        cpx #$1B
        bne -
        ldx #$0D
-       lda vera,x
        jsr save
        stz vera,x
        inx
        cpx #$1B
        bne -
        rts

;! 2 13 : an address has 17 bits, so it goes round. The official emulator's gets bigger
;! 2 16 :
;= 2 ports : VERA's two ports, and how each fetches ahead
ports   .test 2
        stz vera+5                              ; Port 0 at $00100, up by 1
        stz vera+0
        lda #1
        sta vera+1
        lda #$10
        sta vera+2
        ldx #0
-       txa
        sta vera+3
        inx
        cpx #16
        bne -
        lda vera+0
        jsr save
        lda vera+1
        jsr save
        lda vera+2
        jsr save
        lda #1                                  ; Port 1 at $00105, up by 1
        sta vera+5
        lda #5
        sta vera+0
        lda #1
        sta vera+1
        lda #$10
        sta vera+2
        stz vera+5                              ; Port 0 writes there
        lda #5
        sta vera+0
        lda #$AA
        sta vera+3
        lda vera+4                              ; Port 1 has the old one already
        jsr save
        lda vera+4
        jsr save
        lda #5
        sta vera+0
        lda vera+3
        jsr save
        lda vera+3
        jsr save
        lda #$18                                ; Down
        sta vera+2
        lda vera+3
        jsr save
        lda vera+3
        jsr save
        lda vera+3
        jsr save
        lda vera+0
        jsr save
        stz vera+0                              ; Off the bottom, and the top
        stz vera+1
        lda #$18
        sta vera+2
        lda vera+3
        lda vera+0
        jsr save
        lda vera+1
        jsr save
        lda vera+2
        jsr save
        lda #$11
        sta vera+2
        lda vera+3
        lda vera+0
        jsr save
        lda vera+1
        jsr save
        lda vera+2
        jsr save
        rts

;= 3 steps : each step, up and down, from $08000
;= 4 -
;= 5 -
steps   .test 3
        stz vera+5
        ldx #0
-       stz vera+0
        lda #$80
        sta vera+1
        txa
        asl
        asl
        asl
        asl
        sta vera+2
        lda vera+3
        lda vera+0
        jsr save
        lda vera+1
        jsr save
        stz vera+0
        lda #$80
        sta vera+1
        lda vera+2
        ora #8
        sta vera+2
        lda vera+3
        lda vera+0
        jsr save
        lda vera+1
        jsr save
        lda vera+2
        jsr save
        inx
        cpx #16
        bne -
        rts

;= 6 lines : SCANLINE counts, and the cycles in 100 lines, by timer 1
;# 6 : 9B FF FF 00
lines   .test 6
        stz vera+6
-       lda vera+8                              ; Wait for line 20 (or 276)
        cmp #20
        bne -
        lda #$80                                ; $FF80, less 25600, is $9B80
        sta via1+4
        lda #$FF
        sta via1+5
-       lda vera+8
        cmp #120
        bne -
        lda via1+5
        jsr save
        ldx #0                                  ; The highest line seen in 768
        ldy #6                                  ; Waits of 128 lines
_wait   lda #$FF
        sta via1+4
        sta via1+5
-       lda vera+6                              ; Bit 8 of it
        and #$40
        beq +
        cpx vera+8
        bcs +
        ldx vera+8
+       bit via1+5
        bmi -
        dey
        bne _wait
        txa
        jsr save
-       lda vera+6                              ; It stays at 511 for lines 511 to 524
        and #$40
        beq -
        lda vera+8
        cmp #$FF
        bne -
        lda #<(512+2048)                        ; 10 lines
        sta via1+4
        lda #>(512+2048)
        sta via1+5
-       bit via1+13
        bvc -
        lda vera+8
        jsr save
-       lda vera+8                              ; then goes to 0
        cmp #$FF
        beq -
        jsr save
        rts

;= 7 timers : the VIAs' two timers, one shot and free running
timers  .test 7
        lda #$7F
        sta via1+14
        stz via1+11
        lda #100
        sta via1+4
        stz via1+5
        lda via1+13
        and #$40
        jsr save                                ; Not yet
        ldx #30
-       dex
        bne -
        lda via1+13
        and #$40
        jsr save                                ; Now
        lda via1+4
        lda via1+13
        and #$40
        jsr save                                ; Reading it cleared it
        ldx #200
-       dex
        bne -
        lda via1+13
        and #$40
        jsr save                                ; Only once
        lda #$40                                ; Free running
        sta via1+11
        lda #200
        sta via1+4
        stz via1+5
        ldy #0
        ldx #4
-       bit via1+13
        bvc -
        lda via1+4
        iny
        dex
        bne -
        tya
        jsr save
        stz via1+11
        lda #50                                 ; Timer 2
        sta via1+8
        stz via1+9
        lda via1+13
        and #$20
        jsr save
        ldx #20
-       dex
        bne -
        lda via1+13
        and #$20
        jsr save
        lda via1+14
        jsr save
        lda #$C0
        sta via1+14
        lda via1+14
        jsr save
        lda #$7F
        sta via1+14
        rts

;= 8 clock : the SMC and the clock chip, by the ROM's own I2C routines
clock   .test 8
        stz $01
        ldx #$6F                                ; Memory in the clock
        ldy #$30
        lda #$5A
        jsr $FEC9                               ; i2c_write_byte
        lda #0
        rol
        jsr save
        ldx #$6F
        ldy #$30
        jsr $FEC6                               ; i2c_read_byte
        php
        jsr save
        plp
        lda #0
        rol
        jsr save
        ldx #$42                                ; No key
        ldy #7
        jsr $FEC6
        jsr save
        ldx #$33                                ; Nobody
        ldy #7
        jsr $FEC6
        php
        jsr save
        plp
        lda #0
        rol
        jsr save
        rts

;= 9 interrupts : vertical blank, a line's, and a timer's, how many and on which lines
;# 9 : 04 04 06 E0 64 00 08
interrupts
        .test 9
        lda #$4C                                ; The ROM's vector goes to here (a JMP)
        sta $038B
        lda #<handler
        sta $038C
        lda #>handler
        sta $038D
        ldx #15
-       stz $5000 + 9*32,x
        dex
        bpl -
        lda #7
        sta vera+7
        lda #100                                ; Line 100
        sta vera+8
        lda #$03
        sta vera+6
        lda #$C0                                ; A timer, about every 10000 cycles
        sta via1+14
        lda #$40
        sta via1+11
        lda #<10000
        sta via1+4
        lda #>10000
        sta via1+5
        cli
-       lda $5000 + 9*32                        ; 4 frames
        cmp #4
        bcc -
        sei
        stz vera+6
        lda #$7F
        sta via1+14
        stz via1+11
        lda vera+7
        lda #7
        sta vera+7
        lda vera+7
        sta $5000 + 9*32 + 6                    ; Only the sound's is left : the FIFO is empty.
        lda $5000 + 9*32 + 2                    ; Timers : 52, or so
        lsr
        lsr
        lsr
        sta $5000 + 9*32 + 2
        rts

handler pha
        lda vera+7
        and #1
        beq +
        sta vera+7
        inc $5000 + 9*32
        lda vera+8
        sta $5000 + 9*32 + 3
+       lda vera+7
        and #2
        beq +
        sta vera+7
        inc $5000 + 9*32 + 1
        lda vera+8
        sta $5000 + 9*32 + 4
+       bit via1+13
        bvc +
        lda via1+4
        inc $5000 + 9*32 + 2
+       pla
        rti

;~ 10
;= 10 nothing : addresses with nothing there, and banks that aren't (512K)
nothing .test 10
        ldx #0                                  ; $9F60, $9F90 and $9FC0. ($9FA0 is the twin's own.)
-       lda $9F60,x
        jsr save
        txa
        clc
        adc #$30
        tax
        cpx #$90
        bne -
        lda #64
        sta $00
        lda #$55
        sta $A000
        lda $A000
        jsr save
        lda #1
        sta $00
        lda #40
        sta $01
        lda $C123
        jsr save
        stz $01
        rts

;= 11 palette : what is read back of colours is what was written
palette .test 11
        stz vera+5
        stz vera+0
        lda #$FA
        sta vera+1
        lda #$11
        sta vera+2
        lda #$BC
        sta vera+3
        lda #$FA
        sta vera+3
        stz vera+0
        lda vera+3
        jsr save
        lda vera+3
        jsr save
        rts

;= 12 vectors : BRK with ROM bank 4 selected : the vector is still bank 0's, which stays, and $01 doesn't change
vectors .test 12
        lda #$4C                        ; The ROM's vector goes to $038B
        sta $038B
        lda #<_broken
        sta $038C
        lda #>_broken
        sta $038D
        lda #4
        sta $01
        brk
        .byte 0
        lda $01                         ; Back here, with bank 0 still there
        jsr save
        lda $FFFE
        jsr save
        lda #4
        sta $01
        lda $FFFE
        jsr save
        stz $01
        rts
_broken pha
        lda $01
        jsr save
        lda $FFFE
        jsr save
        lda $FFFF
        jsr save
        pla
        rti
