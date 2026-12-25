; *******************************************************************************************
;
;       Name :      loops.asm
;       Purpose :   The sanity check's 65C02 programs. Each repeats for ever.
;       Date :      24th December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
;
;       The file is three blocks, which cpuloops.c puts in memory :
;
;           4K              $1000   the programs, started by the jumps at the start
;           256 bytes       $A000   in every RAM bank
;           16K             $C000   in every ROM bank
;
                .cpu    "w65c02"

passes = $10                                    ; Times round (2 bytes)
frames = $14                                    ; Interrupts (2 bytes)
src = $20
dst = $22
key = $24
work = $26
count = $27

ADDRL = $9F20
ADDRM = $9F21
ADDRH = $9F22
DATA0 = $9F23
DATA1 = $9F24
CTRL = $9F25
ISR = $9F27

                .logical $1000
                jmp     Ordinary
                jmp     Banks
                jmp     CopyRAM
                jmp     Fill
                jmp     CopyVideo
                jmp     LongROM
                jmp     ManyROM
Interrupt       pha
                lda     #1                      ; Acknowledge it.
                sta     ISR
                inc     frames
                bne     +
                inc     frames+1
+               pla
                rti
;
;       Ordinary code : 1K copied with something added, by a call for each page, then the low
;       bytes of the squares of 0-63, by shifting and adding.
;
Ordinary        lda     #$55
                sta     key
_Again          stz     src
                stz     dst
                lda     #$40
                sta     src+1
                lda     #$50
                sta     dst+1
                ldx     #4
_Page           jsr     AddPage
                inc     src+1
                inc     dst+1
                dex
                bne     _Page
                ldx     #63
_Square         stx     work
                txa
                jsr     Multiply
                sta     $5400,x
                dex
                bpl     _Square
                jsr     Passed
                bra     _Again

AddPage         ldy     #0
_Byte           lda     (src),y
                clc
                adc     key
                sta     (dst),y
                bpl     _Next
                inc     count
_Next           iny
                bne     _Byte
                rts

Multiply        sta     key+1                   ; A * work, the low byte
                lda     #0
                ldy     #8
_Bit            asl     a
                asl     key+1
                bcc     _None
                clc
                adc     work
_None           dey
                bne     _Bit
                rts

Passed          inc     passes
                bne     +
                inc     passes+1
+               rts
;
;       A call to each of 31 ROM banks, and 31 RAM banks.
;
Banks           ldx     #1
_Next           stx     $00
                stx     $01
                jsr     $C000
                jsr     $A000
                inx
                cpx     #32
                bne     _Next
                jsr     Passed
                bra     Banks
;
;       64K of banked RAM to video RAM : banks 0-7, then 8-15, and so on to 63.
;
CopyRAM         stz     ADDRL
                stz     ADDRM
                lda     #$10
                sta     ADDRH
                lda     passes
                asl     a
                asl     a
                asl     a
                and     #63
                sta     $00
                stz     src
_Bank           lda     #$A0
                sta     src+1
_Page           ldy     #0
_Byte           lda     (src),y
                sta     DATA0
                iny
                bne     _Byte
                inc     src+1
                lda     src+1
                cmp     #$C0
                bne     _Page
                inc     $00
                lda     $00
                and     #7
                bne     _Bank
                jsr     Passed
                bra     CopyRAM
;
;       $00000-$1EFFF of video RAM filled, as quickly as can be.
;
Fill            stz     ADDRL
                stz     ADDRM
                lda     #$10
                sta     ADDRH
                ldy     #31
                lda     passes
_Block          ldx     #0
_Bytes          .rept   16
                sta     DATA0
                .endrept
                inx
                bne     _Bytes
                dey
                bne     _Block
                jsr     Passed
                bra     Fill
;
;       32K of video RAM copied to $10000, from one port to the other.
;
CopyVideo       stz     CTRL
                stz     ADDRL
                stz     ADDRM
                lda     #$10
                sta     ADDRH
                inc     CTRL
                stz     ADDRL
                stz     ADDRM
                lda     #$11
                sta     ADDRH
                ldy     #16
_Block          ldx     #0
_Bytes          .rept   8
                lda     DATA0
                sta     DATA1
                .endrept
                inx
                bne     _Bytes
                dey
                bne     _Block
                jsr     Passed
                bra     CopyVideo
;
;       Nearly 16K of code, with no loops, in one ROM bank ; and in 16 of them, one after another.
;
LongROM         jsr     $C100
                jsr     Passed
                bra     LongROM

ManyROM         inc     $01
                lda     $01
                and     #15
                sta     $01
                jsr     $C100
                jsr     Passed
                bra     ManyROM

                .cerror * > $2000,"Too long"
                .fill   $2000-*
                .endlogical
;
;       In every RAM bank : add to the 4 bytes the ROM put at $A080, into $A0A0.
;
                .logical $A000
                ldy     #3
-               lda     $A080,y
                eor     #$FF
                sta     $A0A0,y
                dey
                bpl     -
                rts
                .fill   $A100-*
                .endlogical
;
;       In every ROM bank : copy 4 bytes (which are different in each) to $A080.
;
                .logical $C000
                ldy     #3
-               lda     $C040,y
                sta     $A080,y
                dey
                bpl     -
                rts
                .fill   $C100-*
;
;       The long code : it adds up $4000-$40FF, over and over, into $5500, and copies that
;       to $5501 at the end.
;
total = 800
i               .var    0
                .rept   total
                ldx     #i & $FF
                clc
                lda     $4000,x
                adc     $5500
                sta     $5500
                sta     $30 + (i & 15)
                lda     $30 + (i & 15)
                bne     +
                nop
+
i               .var    i + 1
                .endrept
                lda     $5500
                sta     $5501
                rts
                .cerror * > $FF00,"Too long"
                .fill   $FFFA-*
                .word   Interrupt,$1000,Interrupt
                .endlogical
