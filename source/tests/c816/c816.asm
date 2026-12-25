; *******************************************************************************************
;
;       Name :      c816.asm
;       Purpose :   Tests of the 65C816 in the X16 : each puts its results in memory from $5000, to
;                   be compared with the official emulator's (source/scripts/x16compare.py -c816).
;       Date :      24th December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
;
;       As machine.asm : each result is a byte, each test starts at a multiple of 32 bytes, and has a
;       name in the ";=" lines. The tests begin and end in emulation mode.

out     = $20                                   ; Where the next result goes
incop   = $033E                                 ; The KERNAL's vector for COP in native mode
vera    = $9F20
via2    = $9F10

        .cpu "65816"
        .as
        .xs
        * = $1000

        sei
        lda $30                                 ; Which test
        asl
        tax
        jmp (table,x)
table   .word widths,banks,far,moves,stack,decimal,port,copped,timing,direct,indexed,jumps

test    .macro                                  ; Start of a test : its page
        lda #<($5000 + \1 * 32)
        sta out
        lda #>($5000 + \1 * 32)
        sta out+1
        .endmacro

native  .macro                                  ; 16 bits, both
        clc
        xce
        rep #$30
        .al
        .xl
        .endmacro

emulate .macro
        sec
        xce
        .as
        .xs
        .endmacro

save    phy                                     ; Add A to the results
        ldy #0
        sta (out),y
        ply
        inc out
        bne +
        inc out+1
+       rts

;= 0 widths : 16 bit sums, and what going back to 8 bits keeps
widths  .test 0
        .native
        lda #$1234
        clc
        adc #$F0F0
        sta $40
        php
        ldx #$ABCD
        ldy #$FFFF
        iny
        php
        sep #$10                                ; X's top half goes
        .xs
        rep #$10
        .xl
        stx $42
        lda #$8001
        asl a
        ror $40
        sta $44
        php
        sep #$20                                ; B stays
        .as
        lda #$55
        xba
        sta $46
        xba
        sta $47
        pla
        sta $48
        pla
        sta $49
        pla
        sta $4A
        .emulate
        php
        pla
        sta $4B
        ldx #0
-       lda $40,x
        jsr save
        inx
        cpx #12
        bne -
        rts

;= 1 banks : the data and program banks can be anything, and are ignored
banks   .test 1
        lda #$5A
        sta $4000
        lda #$12
        pha
        plb
        lda $4000
        jsr save
        lda #$A5
        sta $4001
        phb
        pla
        jsr save
        lda #0
        pha
        plb
        lda $4001
        jsr save
        jsl $031000+_far-$1000                  ; The same code, in bank 3
        jsr save
        phk
        pla
        jsr save
        rts
_far    phk
        pla
        rtl

;= 2 far : 24 bit addresses, which are their low 16 bits
far     .test 2
        lda #$77
        sta $014100
        lda $4100
        jsr save
        lda #$88
        sta $4101
        lda $FF4101
        jsr save
        ldx #2
        lda #$99
        sta $054100,x
        lda $4102
        jsr save
        lda #$00
        sta $50
        lda #$41
        sta $51
        lda #$07
        sta $52
        lda [$50]
        jsr save
        ldy #1
        lda [$50],y
        jsr save
        lda #3                                  ; RAM bank 3, by a far address
        sta $020000
        lda $00
        jsr save
        rts

;= 3 moves : MVN and MVP
moves   .test 3
        ldx #63
-       txa
        eor #$5A
        sta $4200,x
        dex
        bpl -
        .native
        phb
        lda #31
        ldx #$4200
        ldy #$4240
        mvn #$01,#$02
        sta $40
        stx $42
        sty $44
        lda #15
        ldx #$420F
        ldy #$4218
        mvp #$00,#$00
        stx $46
        sty $48
        plb
        .emulate
        ldx #0
-       lda $40,x
        jsr save
        inx
        cpx #10
        bne -
        lda $4240
        jsr save
        lda $425F
        jsr save
        lda $4260
        jsr save
        lda $4209
        jsr save
        lda $4218
        jsr save
        lda $4217
        jsr save
        rts

;= 4 stack : anywhere in native mode, in page 1 in emulation mode
stack   .test 4
        tsx
        stx $4F
        .native
        lda #$4400
        tcs
        lda #$1234
        pha
        pea #$5678
        pei ($20)
        per stack
        lda 7,s
        sta $40
        tsc
        sta $42
        .emulate
        tsc
        xba
        sta $44
        ldx $4F
        txs
        ldx #0
-       lda $40,x
        jsr save
        inx
        cpx #5
        bne -
        ldx #7
-       lda $43F9,x
        jsr save
        dex
        bpl -
        rts

;= 5 decimal : of 16 bits
decimal .test 5
        .native
        sed
        clc
        lda #$1999
        adc #$2345
        sta $40
        php
        sec
        sbc #$5678
        sta $42
        php
        lda #$9999
        sec
        adc #$0000
        sta $44
        php
        cld
        sep #$20
        .as
        pla
        sta $46
        pla
        sta $47
        pla
        sta $48
        .emulate
        ldx #0
-       lda $40,x
        jsr save
        inx
        cpx #9
        bne -
        rts

;= 6 port : 16 bit reads and writes of VERA's two ports
port    .test 6
        stz vera+5
        stz vera+0
        lda #$40
        sta vera+1
        lda #$10
        sta vera+2
        ldx #16                                 ; (Not 0 at first in the official one)
-       stz vera+3
        dex
        bne -
        stz vera+0
        lda #1
        sta vera+5
        lda #$01
        sta vera+0
        lda #$40
        sta vera+1
        lda #$20
        sta vera+2
        .native
        lda #$2211                              ; DATA0, then DATA1
        sta vera+3
        lda #$4433
        sta vera+3
        .emulate
        ldx #0
-       lda vera+0
        jsr save
        lda vera+3
        jsr save
        inx
        cpx #3
        bne -
        stz vera+5
        lda vera+0
        jsr save
        stz vera+0
        ldx #4
-       lda vera+3
        jsr save
        dex
        bne -
        rts

;= 7 cop : its vector in native mode, and what it pushes
copped  .test 7
        lda #<_here
        sta incop
        lda #>_here
        sta incop+1
        lda #4
        sta $01
        .native
        lda #$1234
        cop #$56
        nop
        .emulate
        lda $FFFE                               ; Bank 0, still
        jsr save
        lda $41
        jsr save
        lda $42
        jsr save
        stz $01
        rts
_here   sep #$20
        .as
        lda 1,s                                 ; P
        sta $41
        lda 4,s                                 ; The program's bank
        sta $42
        rep #$20
        rti

;= 8 timing : of 16 bit code, by a timer
;
;       By the data sheet the first loop is 21 x 37 cycles, as it is here. The official emulator doesn't
;       count what is added for 16 bits. The second is 20 x 16, with one added to each instruction that
;       uses a direct page not at a multiple of 256. The official emulator adds more.
;
;! 8 0 : 794 cycles, not 647
;! 8 1 : the same
;! 8 2 : 333 cycles, not 375
timing  .test 8
        lda #0
        sta via2+11
        lda #$FF
        sta via2+4
        sta via2+5
        .native
        ldx #20
-       lda $4000,x
        adc $40
        sta $4300,x
        pha
        pla
        inc $42
        dex
        bpl -
        .emulate
        lda via2+4
        ldx via2+5
        jsr save
        txa
        jsr save
        lda #$FF
        sta via2+4
        sta via2+5
        lda #1
        tcd
        ldx #20
-       lda $40,x
        sta ($50)
        dex
        bne -
        lda #0
        tcd
        lda via2+4
        ldx via2+5
        jsr save
        txa
        jsr save
        rts

;= 9 direct : the direct page, moved
direct  .test 9
        lda #$11
        sta $4500
        lda #$22
        sta $4600
        .native
        lda #$4500
        tcd
        lda $00
        sta $10
        lda #$45F0
        tcd
        ldx #$0010
        lda $00,x
        sta $4512
        lda #0
        tcd
        .emulate
        lda $4510
        jsr save
        lda $4512
        jsr save
        lda #0
        xba
        lda #0
        tcd
        rts

;= 10 indexed : 16 bit indexes, stack relative, and past the end of a bank
indexed .test 10
        .native
        ldx #$4000
        lda #$BEEF
        sta $0700,x
        ldy #$0700
        lda #$4000
        pha
        lda (1,s),y
        sta $40
        pla
        ldx #$FFFF
        lda #$CAFE
        sta $4801,x
        lda $4800
        sta $42
        lda $4700
        sta $44
        .emulate
        ldx #0
-       lda $40,x
        jsr save
        inx
        cpx #6
        bne -
        rts

;= 11 jumps : BRL, JML [], JMP (,X), JSR (,X), and TRB, TSB of 16 bits
jumps   .test 11
        brl _on
        lda #$EE
        jsr save
_on     lda #1
        jsr save
        ldx #2
        jsr (_table,x)
        lda #<_past
        sta $50
        lda #>_past
        sta $51
        lda #9
        sta $52
        jml [$0050]
        lda #$EE
        jsr save
_past   lda #3
        jsr save
        .native
        lda #$F0F0
        sta $40
        lda #$3333
        tsb $40
        php
        lda #$0F0F
        trb $40
        php
        sep #$20
        .as
        pla
        sta $42
        pla
        sta $43
        .emulate
        ldx #0
-       lda $40,x
        jsr save
        inx
        cpx #4
        bne -
        rts
_table  .word 0,_two
_two    lda #2
        jmp save
