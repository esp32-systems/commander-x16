; *******************************************************************************************
; *******************************************************************************************
;
;      Name :      fx.asm
;      Purpose :   VERA FX : random writes to its registers, and uses of the ports.
;      Date :      24th December 2026
;      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       python3 source/scripts/x16compare.py source/tests/fx/fx.asm
;
;       Each test is 32 lots of random things to do, and saves a checksum of all that was read
;       after each lot. Which of FX's modes are allowed depends on the test. Every register read or
;       written is logged from $6000 to $9DFF, to find where two first differ.
;
;= 0 ports : no FX but nibbles, hops, and transparent writes
;= 1 cache : filling it, cycling, writing it, and the multiplier
;= 2 lines : the line helper
;= 3 polygons : the polygon helper, and its lengths
;= 4 affine : the affine helper
;= 5 all : anything at all
;= 6 all2 : and again
;= 7 all3 : and again

vera    = $9F20
random  = $40                                   ; 2 bytes
sum     = $42
count   = $44
lots    = $45
keep    = $46                                   ; The bits of $9F29 this test can have
always  = $47
test    = $48
out     = $49                                   ; 2 bytes
logged  = $4B                                   ; 2 bytes
select  = $4D
mode    = $4E                                   ; $9F29 has this, DCSEL 2

        .cpu "w65c02"
        * = $1000

        sei
        lda $30
        sta test
        tax
        lda _keep,x
        sta keep
        lda _always,x
        sta always
        txa
        asl
        asl
        asl
        asl
        asl
        sta out
        lda #$50
        sta out+1
        txa
        adc #$35
        sta random
        sta random+1
        stz sum
        stz sum+1
        stz logged
        stz mode
        lda #2*2                                ; The multiplier on, and the accumulator 0
        sta vera+5
        lda #$90
        sta vera+12
        stz vera+5
        lda #$60
        sta logged+1

        stz vera+5                              ; Fill 126K of video RAM
        stz vera+0
        stz vera+1
        lda #$10
        sta vera+2
        ldy #0
        ldx #0
-       jsr next
        sta vera+3
        jsr next
        and #$0F                                ; (A lot of 0s, for what is transparent)
        sta vera+3
        stz vera+3
        jsr next
        sta vera+3
        inx
        bne -
        iny
        cpy #126
        bne -

        stz vera+0                              ; Port 0 has gone past what was filled.
        stz vera+1
        stz vera+2
        lda #32
        sta lots
_lot    lda #64
        sta count
-       jsr something
        dec count
        bne -
        lda sum
        eor sum+1
        sta (out)
        inc out
        dec lots
        bne _lot
        rts

_keep   .byte $8C,$F4,$F5,$FE,$F7,$FF,$FF,$FF
_always .byte 0,0,1,2,3,0,0,0

next    lda random                              ; A random number in A
        asl
        rol random+1
        bcc +
        eor #$2D
+       sta random
        eor random+1
        rts

add     eor sum                                 ; Put A in the checksum
        asl
        rol sum+1
        adc #0
        sta sum
        rts

;
;       Three odd things that the official emulator doesn't do as VERA's source does are kept out of :
;       writing DATA1 with the affine helper, cycling with polygons in the two byte order, and lines
;       with ADDR0 stepping by a nibble.
;
put     pha
        lda test
        cmp #2
        pla
        bcc _is0
        cpx #4                                  ; DATA1
        bne _not1
        pha
        lda mode
        and #3
        cmp #3
        beq _skip
        pla
        bra _put
_skip   pla
        rts
_not1   cpx #2                                  ; ADDR0's step
        bne _not2
        pha
        lda vera+5
        lsr
        pla
        bcs _put
        and #$FB
_not2   cpx #12                                 ; $9F2C, DCSEL 2
        bne _not3
        pha
        lda vera+5
        lsr
        cmp #2
        bne _is
        pla
        and #$FE
        ora #$10                                ; (Accumulating without the multiplier : VERA takes the
        bra _put                                ; cache itself, and the official one the product.)
_is     pla
_not3   ldy test                                ; Polygons : positions under 256, and small steps forward,
        cpy #3                                  ; as lengths are only the same up to 512.
        bne _put
        pha
        lda vera+5
        lsr
        tay
        pla
        cpx #10
        beq _high
        cpx #12
        bne _put
_high   cpy #4
        bne +
        and #$80
+       cpy #3
        bne _put
        and #1
        bra _put
_is0    cpx #12                                 ; Tests 0 and 1 : the multiplier on
        bne _put
        ora #$10
_put    sta vera,x                              ; Write register X, and log it
        pha
        txa
        ora #$80
        bra log

get     lda vera,x                              ; Read register X, and log it
        pha
        jsr add
        txa
log     sta (logged)                            ; The register (and $80 if written), then what
        inc logged
        pla
        sta (logged)
        inc logged
        bne +
        inc logged+1
        ldy logged+1                            ; (Full : it stays in the last page)
        cpy #$9E
        bne +
        dec logged+1
+       rts

something
        jsr next
        and #31
        cmp #20
        bcs _set
        lsr                                     ; Mostly use the ports
        bcs _write
        and #1
        clc
        adc #3
        tax
        bra get
_write  and #1
        clc
        adc #3
        tax
        phx
        jsr next
        and #7                                  ; Often write 0s
        beq +
        jsr next
+       plx
        jmp put

_set    beq _length                             ; 20
        cmp #21
        bne +
        jmp _where
+
        cmp #24
        bcs +
        jmp _address                            ; 22, 23
+
        lda test
        cmp #3
        bne +
        stz vera+4                              ; (Don't leave a 2 bit write waiting.)
+       jsr next                                ; The rest : an FX register, of 5 x 4
        and #7
        cmp #5
        bcc +
        lda #0                                  ; (More of $9F29 to $9F2C, DCSEL 2)
+       inc a
        inc a
        asl
        sta select
        ldx #5
        jsr put
        jsr next
        and #3
        clc
        adc #9
        tax
        lda select
        cmp #2*2
        bne +
        cpx #9
        beq _control
+       phx
        jsr next
        plx
        jsr put
        lda select
        cmp #4*2
        bne +
        jmp settle
+       rts
_control
        jsr next
        and keep
        ora always
        sta mode
        ldx #9
        jsr put
        jmp settle

_length lda #2*2                                ; Lengths, and the control register
        ldx #5
        jsr put
        lda vera+9
        and #3
        cmp #2                                  ; (Only polygons' : in other modes the official emulator's
        bne +                                   ; aren't as VERA's source has them)
        lda #5*2
        ldx #5
        jsr put
        stz vera+4                              ; (The official one only works it out when DATA1 is read,
        lda vera+4                              ; and not if a 2 bit write is waiting.)
        ldx #11
        lda vera+12
        cmp #$C0
        bcs +                                   ; (Less than 0 : the documents and source say these bits
        jsr get                                 ; show it. The official emulator gives a length of 0.)
        ldx #12
        jsr get
+       lda #2*2
        ldx #5
        jsr put
        ldx #9
        jsr get
        lda #6*2                                ; These do something : reset, or accumulate
        ldx #5
        jsr put
        jsr next
        and #1
        tax
        lda vera+9,x                            ; (What is read is the version : the two aren't the same.)
        rts

_where  jsr next                                ; Where a port is
        and #1
        ldx #5
        jsr put
        ldx #0
        jsr get
        ldx #1                                  ; (Not the top bit : the official one's can be over 17 bits.)
        jmp get

_address                                        ; Set a port's : in the lower 64K, stepping by anything
        jsr next
        and #1
        ldx #5
        jsr put
        jsr next
        ldx #0
        jsr put
        jsr next
        and #$7F
        ora #$20
        ldx #1
        jsr put
        jsr next
        and #$FE
        cmp #$60
        bcc +
        and #$0E                                ; (4s often, for hops)
        ora #$30
+       ldx #2
        jsr put
        lda test
        cmp #3
        bne +
        lda random                              ; (With 2 bit polygons a write of 2 bits is waiting : do it.)
        sta vera+4
+       rts

;
;       Setting a position, or a mode after one, finds ADDR1 again in VERA's source. It doesn't in the
;       official emulator, so set it here. (With 2 bit polygons off, or only its last 2 bits are set.)
;
settle  lda #2*2+1
        ldx #5
        jsr put
        jsr next
        and #$FE
        ldx #10
        jsr put
        jsr next
        ldx #0
        jsr put
        jsr next
        and #$7F                                ; (Not near either end : the official one's can pass them.)
        ora #$20
        ldx #1
        jsr put
        jsr next
        and #$7E
        ldx #2
        jsr put
        jsr next
        ldx #10
        jmp put
