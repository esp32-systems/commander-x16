; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      sound.asm
;       Purpose :   What the CPU sees of the sound : the PCM's FIFO, and the YM2151's status.
;       Date :      24th December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       For x16compare.py. The official emulator only runs these with its sound on, which it isn't
;       there, so what the results should be is given : from VERA's source, and the data sheet. Times are
;       in cycles, by VIA 1's timer, and only their high byte is kept.
;
;= 1 the FIFO's flags, and how much it holds
;# 1 : 40 08 00 08 00 00 00 80 FF 0F 80 40 08 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
;= 2 it is low at 1024, each way
;# 2 : 08 00 00 08 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
;= 3 how long to be low, by its interrupt : 101 samples of 4 bytes, 401 of 1 (65,700 : it goes round), and at half the rate
;# 3 : 40 00 01 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
;= 4 the YM2151 is busy for 143 cycles after data, and not after an address
;# 4 : 00 80 80 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
;= 5 its timers : A after 100 samples, B after 32, and only with their flags on
;# 5 : 01 37 02 11 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00

        .cpu "w65c02"
ptr = $32
irq = $0314
        * = $1000
        sei
        lda #0
        sta $9f25
        sta $9f26
        sta $9f3c
        lda $30
        asl a
        tax
        jmp (table-2,x)
table   .word test1,test2,test3,test4,test5

fill    lda #1                      ; YX bytes into the FIFO
        cpx #0
        bne fill1
        cpy #0
        beq fill3
        dey
fill1   sta $9f3d
        dex
        bne fill1
        cpy #0
        beq fill3
        dey
        bra fill1
fill3   rts

start   lda #$ff                    ; time from here
        sta $9f04
        sta $9f05
        rts
passed  lda $9f05                   ; the high byte of how long
        eor #$ff
        rts
low     lda $9f27
        and #8
        rts

test1   lda #$80
        sta $9f3b
        lda $9f3b
        sta $5020
        jsr low
        sta $5021
        lda #1
        sta $9f3d
        lda $9f3b
        sta $5022
        jsr low
        sta $5023
        stz ptr                     ; how many until it is full
        stz ptr+1
        lda #$80
        sta $9f3b
count   bit $9f3b
        bmi full
        sta $9f3d
        inc ptr
        bne count
        inc ptr+1
        bra count
full    lda $9f3b
        sta $5027
        lda ptr
        sta $5028
        lda ptr+1
        sta $5029
        sta $9f3d                   ; one more is lost
        lda $9f3b
        sta $502a
        lda #$80
        sta $9f3b
        lda $9f3b
        sta $502b
        jsr low
        sta $502c
        rts

test2   lda #$80
        sta $9f3b
        ldx #<1023
        ldy #>1023
        jsr fill
        jsr low
        sta $5040
        sta $9f3d
        jsr low
        sta $5041
        ldx #2                      ; one is played : 1026, then 1022
        ldy #0
        jsr fill
        jsr low
        sta $5042
        lda #$30
        sta $9f3b
        lda #128
        sta $9f3c
        ldx #60
wait2   dex
        bne wait2
        stz $9f3c
        jsr low
        sta $5043
        rts

test3   lda irq                     ; an interrupt goes back to where it was wanted
        pha
        lda irq+1
        pha
        lda #$b0
        ldx #128
        jsr time3
        sta $5060
        lda #$80
        ldx #128
        jsr time3
        sta $5061
        lda #$80
        ldx #64
        jsr time3
        sta $5062
        pla
        sta irq+1
        pla
        sta irq
        rts
time3   sta $9f3b
        phx
        ldx #<1424
        ldy #>1424
        jsr fill
        lda #8
        sta $9f26
        plx
        jsr start
        stx $9f3c
        wai                         ; (with interrupts off, it only goes on)
        jsr passed
        stz $9f26
        stz $9f3c
        rts

test4   lda #$10
        sta $9f40
        lda $9f41
        and #$80
        sta $5080
        sta $9f41
        lda $9f41
        and #$80
        sta $5081
        ldx #18                     ; (5 cycles each)
wait4   dex
        bne wait4
        lda $9f41
        and #$80
        sta $5082
        ldx #10
wait4a  dex
        bne wait4a
        lda $9f41
        and #$80
        sta $5083
        rts

ym      stx $9f40                   ; A into X, once it can be
        pha
ym1     bit $9f41
        bmi ym1
        pla
        sta $9f41
        rts

test5   ldx #$10                    ; A : 1024 - 100, B : 256 - 2
        lda #<(924/4)
        jsr ym
        ldx #$11
        lda #0
        jsr ym
        ldx #$12
        lda #254
        jsr ym
        ldx #$14
        lda #$35
        jsr ym
        jsr start
        jsr flag
        sta $50a0
        stx $50a1
        ldx #$14
        lda #$3a
        jsr ym
        jsr start
        jsr flag
        sta $50a2
        stx $50a3
        ldx #$14                    ; running, but not asked to say so
        lda #$33
        jsr ym
        ldy #60
wait5   ldx #0
wait5a  dex
        bne wait5a
        dey
        bne wait5
        lda $9f41
        and #3
        sta $50a4
        ldx #$14
        lda #$30
        jsr ym
        lda $9f41
        and #3
        sta $50a5
        rts
flag    lda $9f41
        and #3
        beq flag
        pha
        jsr passed
        tax
        pla
        rts
