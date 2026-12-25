; *******************************************************************************************
; *******************************************************************************************
;
;       Name :      stress.asm
;       Purpose :   Gives the video and sound as much to do as it can, and shows how many frames
;                   the emulator has to skip.
;       Date :      24th December 2026
;       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
;
; *******************************************************************************************
; *******************************************************************************************
;
;       All at 640 x 480, in 256 colours : two layers of 16 x 16 tiles, scrolling, up to 64 sprites of
;       64 x 64, 8 FM channels, the PSG's 16 voices, and 48.8kHz 16 bit stereo PCM (playing a tune). The keys turn
;       each of them on and off :
;
;           1 layer 0       2 layer 1       3 sprites : 0, 16, 32, 64
;           4 PCM           5 YM2151        6 PSG
;           7 FX            Q resets
;
;       FX is VERA's helper for turned pictures : each frame it draws a 64 x 64 one, a little further
;       round, 4 pixels at a time. A quarter of the sprites show it.
;
;       The panel at the top is part of layer 1, which is always on there : a line interrupt
;       under it sets the layers for the rest. So with everything off 64 lines are still drawn.
;
;       The figures come from the emulator (x16_run.c), and are of the last 100 frames. A real X16, and
;       the official emulator, don't have them : there the panel says so.
;
; *******************************************************************************************

        .cpu "w65c02"

FIGURES = $9FA0                                 ; "TW", then 16 bit counts : frames drawn, frames,
DRAWN   = FIGURES+2                             ; milliseconds, and hundredths of a frame's time that
FRAMES  = FIGURES+4                             ; core 0 was busy
MS      = FIGURES+6
BUSY    = FIGURES+8

PANEL   = 64                                    ; Lines
TOP     = PANEL+4                               ; Sprites stay between these
LOWEST  = 480-64
WINDOW  = 100                                   ; Frames

MAPA    = $08000                                ; Video RAM. The tiles are at 0 : 64 letters, then 32
MAPB    = $0A000                                ; for layer 0, and 32 with holes for layer 1.
RINGS  = $0C000                                ; 4 of the sprites, 4K each
SPRITERAM = $1FC00
TEXTILE = $10000                                ; 65 tiles of 8 x 8, the first empty,
TEXMAP  = $11800                                ; and 8 x 8 of them
TURNED  = $12000                                ; What is drawn : one is shown, and one drawn on

        * = $22
ptr     .word ?
wave    .word ?                                 ; Where the PCM has got to
temp    .word ?
count   .byte ?
colour  .byte ?
tick    .byte ?                                 ; Counts frames shown
seen    .byte ?
bottom  .byte ?                                 ; DC_VIDEO under the panel
layer0  .byte ?                                 ; What is on
layer1  .byte ?
pcm     .byte ?
fm      .byte ?
psg     .byte ?
fx      .byte ?
sprites .byte ?                                 ; How many
old     .word ?                                 ; The KERNAL's interrupt
x0      .word ?                                 ; Scrolling
y0      .word ?
x1      .word ?
y1      .word ?
down    .byte ?
shown   .byte ?                                 ; Which turned picture : $00 or $10
angle   .byte ?                                 ; 0-127
atx     .word ?                                 ; The start of its row, in the texture : 8.8 bits
aty     .word ?
rowx    .word ?                                 ; And to the next
rowy    .word ?
step    .byte ?                                 ; Of the tune, and its place in the 4 bars
place   .byte ?
chord   .byte ?                                 ; 0-3
arp     .byte ?                                 ; The arpeggio's last channel
waveend .word ?
number  .word ?
digit   .byte ?
row     .byte ?                                 ; Where text goes
row1    .byte ?
last    .word ?,?,?                             ; The figures when this 100 began : drawn, ms, busy
was     .byte ?                                 ; Frames drawn at the last frame, and
inrow   .byte ?                                 ; how many since haven't been
most    .byte ?
left    .byte ?                                 ; Of the 100
has     .byte ?                                 ; Are there figures ?

vaddr   .macro                                  ; Port 0 to a video address, stepping by 1
        lda #<\1
        sta $9F20
        lda #>(\1 & $FFFF)
        sta $9F21
        lda #$10 | (\1 >> 16)
        sta $9F22
        .endmacro

        * = $0801
        .word next,10
        .byte $9E
        .text "2064",0
next    .word 0
        * = $0810

; *******************************************************************************************
;       Start, and the main loop
; *******************************************************************************************

        sei
        stz $9F25
        lda #$01                                ; Nothing shown until it is ready
        sta $9F29
        jsr tiles
        jsr maps
        jsr images
        jsr texture
        jsr variables
        jsr fmstart
        jsr labels
        jsr settings
        jsr video
        lda $0314
        sta old
        lda $0315
        sta old+1
        lda #<interrupt
        sta $0314
        lda #>interrupt
        sta $0315
        lda #PANEL
        sta $9F28
        lda #3
        sta $9F27
        sta $9F26
        cli

main    jsr feed                                ; The PCM can't wait long : 5ms.
        lda tick
        cmp seen
        beq main
        inc seen
        jsr scroll
        jsr move
        jsr colours
        jsr feed
        jsr tune
        jsr voices
        jsr feed
        jsr turn
        jsr feed
        jsr measure
        jsr keys
        bra main

;
;       Line PANEL : what is under it. The vertical blank : the panel, then the KERNAL (its keyboard).
;
interrupt
        lda $9F25                               ; (FX may be using the other registers there.)
        pha
        stz $9F25
        lda $9F27
        and #2
        beq vertical
        lda bottom
        sta $9F29
        lda x1
        sta $9F37
        lda x1+1
        sta $9F38
        lda y1
        sta $9F39
        lda y1+1
        sta $9F3A
        lda #2
        sta $9F27
        pla
        sta $9F25
        ply
        plx
        pla
        rti
vertical
        lda #$21                                ; Layer 1, not scrolled
        sta $9F29
        stz $9F37
        stz $9F38
        stz $9F39
        stz $9F3A
        inc tick
        pla
        sta $9F25
        jmp (old)

; *******************************************************************************************
;       Making the picture
; *******************************************************************************************

video   lda #128                                ; 640 x 480
        sta $9F2A
        sta $9F2B
        stz $9F2C
        ldx #6
video1  lda layers,x
        sta $9F2D,x
        lda layers+7,x
        sta $9F34,x
        dex
        bpl video1
        lda #$21
        sta $9F29
        rts
layers  .byte $53,MAPA>>9,3,0,0,0,0             ; 64 x 64, 8 bits a pixel, 16 x 16 tiles
        .byte $53,MAPB>>9,3,0,0,0,0

;
;       The letters are the KERNAL's, twice the size. Then patterns.
;
tiles   ldx #0                                  ; The 512 bytes of the first 64
tiles1  txa
        sta $9F20
        lda #$F0
        sta $9F21
        lda #$11
        sta $9F22
        lda $9F23
        sta letters,x
        txa
        sta $9F20
        lda #$F1
        sta $9F21
        lda $9F23
        sta letters+256,x
        inx
        bne tiles1
        #vaddr 0
        lda #<letters
        sta ptr
        lda #>letters
        sta ptr+1
tiles2  jsr tiles3                              ; Each row twice
        jsr tiles3
        inc ptr
        bne tiles2
        inc ptr+1
        lda ptr+1
        cmp #>(letters+512)
        bne tiles2
        bra pattern
tiles3  lda (ptr)
        ldx #8
tiles4  asl a
        tay
        lda #6                                  ; Blue, and white
        bcc tiles5
        lda #1
tiles5  sta $9F23
        sta $9F23
        tya
        dex
        bne tiles4
        rts

pattern stz count                               ; 64 tiles of 256 : (x eor y) and the tile's number,
pattern1
        ldy #0                                  ; in the 240 colours from 16
pattern2
        tya
        lsr a
        lsr a
        lsr a
        lsr a
        sta temp
        tya
        and #15
        eor temp
        clc
        adc count
        adc count
        adc count
        and #127
        adc #16
        ldx count
        cpx #32
        bcc pattern3
        eor #$80                                ; Layer 1's : other colours, and a hole in the middle
        sta temp
        tya
        and #$0C
        beq pattern4
        cmp #$0C
        beq pattern4
        tya
        and #$C0
        beq pattern4
        cmp #$C0
        beq pattern4
        stz temp
pattern4
        lda temp
pattern3
        sta $9F23
        iny
        bne pattern2
        inc count
        lda count
        cmp #64
        bne pattern1
        rts

maps    #vaddr MAPA
        lda #64
        jsr map
        #vaddr MAPB
        lda #96
map     sta temp                                ; 64 x 64 of its 32 tiles, flipped in all ways
        ldy #0
map1    ldx #0
map2    txa
        sty temp+1
        eor temp+1
        and #31
        clc
        adc temp
        sta $9F23
        txa
        and #3
        asl a
        asl a
        sta $9F23
        inx
        cpx #64
        bne map2
        iny
        cpy #64
        bne map1
        rts

images  #vaddr RINGS                            ; Rings : (x * x + y * y) / 64
        stz count
        stz colour
images1 ldy #0
images2 ldx #0
images3 lda squares,x
        clc
        adc squares,y
        bcs images4
        cmp #250/2
        bcs images4
        asl a
        ldx count
        clc
        adc shades,x
        ora #16
        bra images5
images4 lda #0
images5 sta $9F23
        inc colour                              ; (It counts X, as X is used)
        ldx colour
        cpx #64
        bne images3
        stz colour
        iny
        cpy #64
        bne images2
        inc count
        lda count
        cmp #4
        bne images1
        rts
shades  .byte 0,64,128,192
squares .for i = 0,i < 64,i += 1
        .byte ((i-32)*(i-32)+4)/8
        .next

; *******************************************************************************************
;       Each frame
; *******************************************************************************************

scroll  inc x0                                  ; Layer 0 : one way, all the time
        bne scroll1
        inc x0+1
scroll1 lda x0
        sta $9F30
        lda x0+1
        sta $9F31
        lda x0
        sta $9F32
        lda x0+1
        sta $9F33
        sec                                     ; Layer 1 : the other way, and up and down. The panel's
        lda x1                                  ; rows are never reached.
        sbc #2
        sta x1
        bcs scroll2
        dec x1+1
scroll2 lda down
        beq scroll3
        inc y1
        bne scroll4
        inc y1+1
        lda y1+1
        cmp #2
        bne scroll4
        stz down
scroll3 lda y1
        bne scroll5
        dec y1+1
scroll5 dec y1
        lda y1
        ora y1+1
        bne scroll4
        inc down
scroll4 rts

;
;       The sprites : each moves, turning at the edges.
;
move    #vaddr SPRITERAM
        ldx #0
move1   cpx sprites
        bcc move2
        cpx #64
        bcs moved
        lda #6                                  ; The others aren't shown.
        jsr skip
        stz $9F23
        lda #1
        jsr skip
        inx
        bra move1
moved   rts
move2   lda pxlow,x                             ; X, from 0 to 575
        clc
        adc xspeed,x
        sta pxlow,x
        lda xspeed,x
        bmi move3
        lda pxhigh,x
        adc #0
        bra move4
move3   lda pxhigh,x
        adc #$FF
move4   sta pxhigh,x
        bmi move5
        cmp #2
        bcc move6
        lda pxlow,x
        cmp #<576
        bcc move6
        lda xspeed,x                            ; Turn, if it isn't on the way back
        bpl move5a
        bra move6
move5   lda xspeed,x
        bpl move6
move5a  eor #$FF
        inc a
        sta xspeed,x
move6   lda py,x                                ; Y, in twos
        clc
        adc yspeed,x
        sta py,x
        cmp #LOWEST/2
        bcs move7
        cmp #TOP/2
        bcs move8
        lda yspeed,x
        bmi move7a
        bra move8
move7   lda yspeed,x
        bmi move8
move7a  eor #$FF
        inc a
        sta yspeed,x
move8   lda fx
        beq move8a
        txa
        and #3
        cmp #3
        bne move8a
        lda shown                               ; The turned one
        asl a
        asl a
        asl a
        sta $9F23
        lda #$80 | (TURNED >> 13)
        sta $9F23
        bra move8b
move8a  txa                                     ; Which image
        and #3
        asl a
        asl a
        asl a
        asl a
        asl a
        asl a
        asl a
        sta $9F23
        txa
        and #2
        lsr a
        ora #$80 | (RINGS >> 13)
        sta $9F23
move8b  lda pxlow,x
        sta $9F23
        lda pxhigh,x
        sta $9F23
        lda py,x
        asl a
        sta $9F23
        lda #0
        rol a
        sta $9F23
        txa                                     ; In front of either layer
        and #4
        ora #8
        sta $9F23
        lda #$F0
        sta $9F23
        inx
        txa
        and #15
        bne move9
        phx                                     ; (The PCM doesn't use the port.)
        jsr feed
        plx
move9   jmp move1

skip    tay                                     ; Leave A bytes as they are
skip1   lda $9F23
        dey
        bne skip1
        rts

TURNS   = 128
SCALE   = 1.2
turn    lda fx
        bne turn0
        rts
turn0   lda tick
        and #TURNS-1
        tax
        stz $9F25                               ; Port 0 : the picture that isn't shown, 4 bytes at a time
        stz $9F20
        lda shown
        eor #$10
        ora #>(TURNED & $FFFF)
        sta $9F21
        lda #$30 | (TURNED >> 16)
        sta $9F22
        lda #1                                  ; Port 1 : where the position is
        sta $9F25
        stz $9F22
        lda #2 << 1
        sta $9F25
        lda #$63                                ; Write the cache, fill it, and affine
        sta $9F29
        lda #((TEXTILE >> 9) & $FC) | 2         ; Outside the map is tile 0.
        sta $9F2A
        lda #((TEXMAP >> 9) & $FC) | 1          ; 8 x 8 tiles
        sta $9F2B
        stz $9F2C                               ; (The cache's first byte)
        lda #3 << 1
        sta $9F25
        lda coslow,x                            ; Along a row
        sta $9F29
        lda coshigh,x
        and #$7F
        sta $9F2A
        lda sinlow,x
        sta $9F2B
        lda sinhigh,x
        and #$7F
        sta $9F2C
        lda coshigh,x                           ; Down one, it is (-sin, cos), with one bit fewer
        cmp #$80
        ror a
        sta rowy+1
        lda coslow,x
        ror a
        sta rowy
        lda sinhigh,x
        cmp #$80
        ror a
        sta rowx+1
        lda sinlow,x
        ror a
        sta rowx
        lda startxl,x
        sta atx
        lda startxh,x
        sta atx+1
        lda startyl,x
        sta aty
        lda startyh,x
        sta aty+1
        ldx #64
turn1   lda #(4 << 1) | 1
        sta $9F25
        lda atx+1
        sta $9F29
        asl a                                   ; (Its sign goes on.)
        lda #0
        adc #$FF
        eor #$FF
        and #7
        sta $9F2A
        lda aty+1
        sta $9F2B
        asl a
        lda #0
        adc #$FF
        eor #$FF
        and #7
        sta $9F2C
        lda #(5 << 1) | 1
        sta $9F25
        lda atx
        sta $9F29
        lda aty
        sta $9F2A
        .for i = 0,i < 16,i += 1
        lda $9F24                               ; 4 pixels into the cache, then out
        lda $9F24
        lda $9F24
        lda $9F24
        stz $9F23
        .next
        sec
        lda atx
        sbc rowx
        sta atx
        lda atx+1
        sbc rowx+1
        sta atx+1
        clc
        lda aty
        adc rowy
        sta aty
        lda aty+1
        adc rowy+1
        sta aty+1
        txa
        and #15
        bne turn2
        phx
        jsr feed
        plx
turn2   dex
        beq turn3
        jmp turn1
turn3
        lda #2 << 1                             ; Off
        sta $9F25
        stz $9F29
        stz $9F25
        lda shown
        eor #$10
        sta shown
        rts

;
;       The texture : a badge, of the KERNAL's letters.
;
texture #vaddr TEXTILE
        ldx #64                                 ; Tile 0 is empty.
texture1
        stz $9F23
        dex
        bne texture1
        stz count
texture2
        ldx count
        lda badge,x
        stz temp+1                              ; Its letter's 8 bytes
        asl a
        asl a
        asl a
        rol temp+1
        sta temp
        clc
        lda #<letters
        adc temp
        sta ptr
        lda #>letters
        adc temp+1
        sta ptr+1
        txa                                     ; Each row's own background
        and #$38
        ora #$44
        sta temp
        ldy #0
texture3
        lda (ptr),y
        ldx #8
texture4
        asl a
        pha
        lda temp
        bcc texture5
        lda #1
texture5
        sta $9F23
        pla
        dex
        bne texture4
        iny
        cpy #8
        bne texture3
        inc count
        lda count
        cmp #64
        bne texture2
        #vaddr TEXMAP
        ldx #1
texture6
        stx $9F23
        inx
        cpx #65
        bne texture6
        rts

;
;       Sixteen colours go round.
;
colours lda #<($FA00 + 32)
        sta $9F20
        lda #$FA
        sta $9F21
        lda #$11
        sta $9F22
        lda tick
        lsr a
        and #15
        tay
        ldx #16
colours1
        lda rainbow,y
        sta $9F23
        lda rainbow+16,y
        sta $9F23
        iny
        tya
        and #15
        tay
        dex
        bne colours1
        rts
rainbow .byte $00,$30,$60,$90,$C0,$F0,$F3,$F6,$F9,$FC,$CF,$9F,$6F,$3F,$0F,$08
        .byte $0F,$0F,$0F,$0F,$0F,$0C,$09,$06,$03,$00,$00,$03,$06,$09,$0C,$0F

; *******************************************************************************************
;       Sound
; *******************************************************************************************

;
;       If less than a quarter of the PCM's FIFO is full, put in 1K. Each chord's wave is a whole number
;       of cycles, going round ; the next chord starts when it gets to the end.
;
feed    lda pcm
        beq fed
        lda $9F27
        and #8
        beq fed
        ldx #4
feed1   sec                                     ; 256 bytes, or what is left
        lda waveend
        sbc wave
        sta temp
        lda waveend+1
        sbc wave+1
        beq feed2
        stz temp
feed2   ldy #0
feed3   .for i = 0,i < 4,i += 1
        lda (wave),y
        sta $9F3D
        iny
        .next
        cpy temp
        bne feed3
        tya
        bne feed4
        inc wave+1
        bra feed5
feed4   clc
        adc wave
        sta wave
        bcc feed5
        inc wave+1
feed5   lda wave
        cmp waveend
        bne feed6
        lda wave+1
        cmp waveend+1
        bne feed6
        phx
        jsr newwave
        plx
feed6   dex
        bne feed1
fed     rts

newwave lda chord
        asl a
        tax
        lda waves,x
        sta wave
        lda waves+1,x
        sta wave+1
        lda waves+2,x
        sta waveend
        lda waves+3,x
        sta waveend+1
        rts
waves   .word wave1,wave2,wave3,wave4,waves5

;
;       The PSG : each of the chord's 4 notes on a pulse, a sawtooth and a triangle, a little out of tune
;       with each other. The other 4 voices are noise, dying away after each beat.
;
voices  #vaddr $1F9C0
        ldx #0
voices1 txa
        and #3
        sta temp
        cmp #3
        beq voices3
        txa                                     ; Which note : 2 bytes for each, 8 for a chord
        lsr a
        lsr a
        sta temp+1
        lda chord
        asl a
        asl a
        ora temp+1
        asl a
        tay
        lda pitches,y
        clc
        adc temp
        sta $9F23
        lda pitches+1,y
        adc #0
        sta $9F23
        lda tick                                ; Loudest at each half bar
        and #63
        lsr a
        lsr a
        eor #$FF
        sec
        adc #36
        bra voices4
voices3 lda #0
        sta $9F23
        txa
        asl a
        ora #$60
        sta $9F23
        lda tick
        and #15
        asl a
        eor #$FF
        sec
        adc #38
voices4 ora #$C0
        ldy psg
        bne voices5
        lda #0
voices5 sta $9F23
        lda temp
        lsr a                                   ; Its wave, by its low 2 bits
        ror a
        ror a
        ora #$3F
        sta $9F23
        inx
        cpx #16
        bne voices1
        rts
note    .function hz                            ; What the PSG wants for a frequency
        .endfunction int(hz * 131072 / 48828.125 + 0.5)
pitches .word note(110.00),note(220.00),note(261.63),note(329.63)
        .word note(87.31),note(220.00),note(261.63),note(349.23)
        .word note(130.81),note(196.00),note(261.63),note(329.63)
        .word note(98.00),note(196.00),note(246.94),note(293.66)

;
;       Write A to the YM2151's register X, when it isn't busy.
;
ym      bit $9F41
        bmi ym
        stx $9F40
        nop
        nop
        sta $9F41
        rts

;
;       Channel n connects its operators in way n.
;
fmstart ldx #0
fmstart1
        phx
        txa
        ora #$D8                                ; Both sides, some feedback
        pha
        txa
        ora #$20
        tax
        pla
        jsr ym
        plx
        inx
        cpx #8
        bne fmstart1
        ldx #$40                                ; Each parameter, of 32 operators
fmstart2
        txa
        lsr a
        lsr a
        lsr a
        sec
        sbc #8
        tay
        lda patch,y
        jsr ym
        inx
        bne fmstart2
        rts
patch   .byte $01,$32,$51,$01                   ; Detune and multiple, for M1, M2, C1, C2
        .byte $24,$28,$24,$18                   ; Levels
        .byte $5F,$5F,$5F,$5F                   ; Attack
        .byte $05,$05,$05,$05                   ; Decay
        .byte $02,$02,$02,$02
        .byte $26,$26,$26,$26                   ; Sustain, release

;
;       The tune : a step every 8 frames, 16 to a bar, and a chord for each of the 4 bars (A minor, F, C
;       and G). Channel 0 has the bass, 1 to 3 the chord, 4 to 6 share an arpeggio, and 7 has the melody.
;
tune    lda tick
        and #7
        bne tune9
        lda step
        inc step
        and #63
        sta place
        lsr a
        lsr a
        lsr a
        lsr a
        sta chord
        lda fm
        beq tune9
        lda place
        and #15
        bne tune2
        lda chord                               ; A new bar : 4 notes
        asl a
        asl a
        tay
        ldx #0
tune1   lda chords,y
        jsr play
        iny
        inx
        cpx #4
        bne tune1
tune2   lda place                               ; The arpeggio's next
        and #7
        sta temp
        lda chord
        asl a
        asl a
        asl a
        ora temp
        tay
        inc arp
        ldx arp
        cpx #7
        bcc tune3
        ldx #4
        stx arp
tune3   lda arpeggio,y
        jsr play
        ldy place
        lda melody,y
        beq tune9
        ldx #7
        jsr play
tune9   rts

play    pha                                     ; Play note A on channel X. X and Y are kept
        phx
        jsr keyup
        plx
        pla
        phx
        pha
        txa
        ora #$28
        tax
        pla
        jsr ym
        pla
        pha
        ora #$78
        ldx #8
        jsr ym
        plx
        rts
keyup   txa                                     ; Channel X's key up
        ldx #8
        jmp ym
silence ldx #7
silence1
        phx
        jsr keyup
        plx
        dex
        bpl silence1
        rts
;
;       Notes are an octave, and then C# 0, D 1, D# 2, E 4, F 5, F# 6, G 8, G# 9, A 10, A# 12, B 13, C 14.
;
chords  .byte $2A,$3A,$3E,$44
        .byte $25,$3A,$3E,$45
        .byte $2E,$38,$3E,$44
        .byte $28,$38,$3D,$41
arpeggio
        .byte $4A,$4E,$54,$4E,$5A,$54,$4E,$54
        .byte $45,$4A,$4E,$4A,$55,$4E,$4A,$4E
        .byte $44,$48,$4E,$48,$54,$4E,$48,$4E
        .byte $41,$48,$4D,$48,$51,$4D,$48,$4D
melody  .byte $54,0,0,0,$51,0,$4E,0,$51,0,$54,0,0,0,$4E,0
        .byte $4A,0,0,0,$4E,0,$55,0,$54,0,$51,0,$4E,0,0,0
        .byte $58,0,0,0,$54,0,$4E,0,$51,0,$54,0,$58,0,$54,0
        .byte $51,0,0,0,$4D,0,$51,0,$54,0,$51,0,$4D,0,0,0

; *******************************************************************************************
;       The keys, and what is on
; *******************************************************************************************

keys    jsr $FFE4
        cmp #'q'
        beq quit
        cmp #'Q'
        beq quit
        sec
        sbc #'1'
        cmp #7
        bcs keys9
        cmp #2
        beq keys3
        tay
        ldx flags,y
        lda 0,x
        eor #1
        sta 0,x
        bra settings
keys3   lda sprites                             ; 0, 16, 32, 64
        beq keys4
        asl a
        cmp #128
        bne keys5
        lda #0
        bra keys5
keys4   lda #16
keys5   sta sprites
        bra settings
keys9   rts
flags   .byte layer0,layer1,0,pcm,fm,psg,fx
quit    sei
        jsr silence
        stz $01
        jmp ($FFFC)

;
;       Do what the flags say, and show them.
;
settings
        lda #$41                                ; VGA, and sprites
        ldx layer0
        beq settings1
        ora #$10
settings1
        ldx layer1
        beq settings2
        ora #$20
settings2
        sta bottom
        lda pcm                                 ; The PCM starts, or stops, with nothing in it.
        cmp pcmwas
        beq settings4
        sta pcmwas
        stz $9F3C
        lda #$BD
        sta $9F3B
        lda pcm
        beq settings4
        jsr newwave
        jsr feed
        lda #128
        sta $9F3C
settings4
        lda fm
        bne settings5
        jsr silence
settings5
        ldy #0                                  ; Show them
settings6
        ldx flags,y
        beq settings7
        lda 0,x
        pha
        lda places,y
        ldx rows,y
        jsr at
        plx
        lda onoff,x
        jsr letter
        lda onoff+2,x
        jsr letter
        lda onoff+4,x
        jsr letter
settings7
        iny
        cpy #7
        bne settings6
        lda places+2
        ldx rows+2
        jsr at
        lda sprites
        sta number
        stz number+1
        lda #2
        ldx #0
        jsr decimal
        lda #WINDOW                             ; Count again from now
        sta left
        stz most
        jmp begin
places  .byte 10,24,38,6,16,27,37
rows    .byte 0,0,0,1,1,1,1

; *******************************************************************************************
;       The figures
; *******************************************************************************************

begin   ldx #0                                  ; (The low bytes first : they keep the high ones.)
begin1  lda DRAWN,x
        sta last,x
        inx
        cpx #2
        bne begin1
begin2  lda MS-2,x
        sta last,x
        inx
        cpx #4
        bne begin2
begin3  lda BUSY-4,x
        sta last,x
        inx
        cpx #6
        bne begin3
        lda last
        sta was
        stz inrow
        rts

measure lda has
        beq measure9
        ldx inrow                               ; Has one been drawn since the last frame ?
        inx
        lda DRAWN
        cmp was
        beq measure1
        ldx #0
measure1
        sta was
        stx inrow
        cpx most
        bcc measure2
        stx most
measure2
        dec left
        beq measure3
measure9
        rts
measure3
        lda #WINDOW
        sta left
        sec                                     ; Skipped : 100 less those drawn, so it is both the
        lda DRAWN                               ; percentage, and hundredths for each frame.
        sbc last
        sta temp
        lda #WINDOW
        sec
        sbc temp
        bcs measure4                            ; (One more can be drawn than there were.)
        lda #0
measure4
        pha
        sta number                              ; As a percentage
        stz number+1
        lda #8
        ldx #2
        jsr at
        lda #3
        ldx #0
        jsr decimal
        pla
        sta number                              ; and for each frame
        stz number+1
        lda #14
        ldx #2
        jsr at
        lda #3
        ldx #2
        jsr decimal
        lda #37
        ldx #2
        jsr at
        lda most
        sta number
        stz number+1
        lda #3
        ldx #0
        jsr decimal
        lda #14                                 ; How long 100 frames took
        ldx #3
        jsr at
        sec
        lda MS
        sbc last+2
        sta number
        lda MS+1
        sbc last+3
        sta number+1
        lda #5
        ldx #0
        jsr decimal
        lda #30
        ldx #3
        jsr at
        sec
        lda BUSY
        sbc last+4
        sta number
        lda BUSY+1
        sbc last+5
        sta number+1
        lda #5
        ldx #2
        jsr decimal
        stz most
        jmp begin

; *******************************************************************************************
;       The panel : 40 letters by 4 rows of layer 1
; *******************************************************************************************

labels  ldx #0
labels1 txa
        and #63
        bne labels2
        phx
        txa
        asl a
        rol a
        rol a
        and #3
        tax
        lda #0
        jsr at
        plx
labels2 lda text,x
        jsr letter
        inx
        bne labels1
        lda FIGURES                             ; Is this our emulator ?
        cmp #'T'
        bne labels3
        lda FIGURES+1
        cmp #'W'
        bne labels3
        lda #1
        sta has
        rts
labels3 lda #0
        ldx #2
        jsr at
        ldx #0
labels4 lda sorry,x
        jsr letter
        inx
        cpx #40
        bne labels4
        lda #0
        ldx #3
        jsr at
        ldx #40
labels5 lda #32
        jsr letter
        dex
        bne labels5
        rts

        .enc "tile"                             ; The tiles' numbers : the screen's codes
        .cdef "@@",0
        .cdef "az",1
        .cdef " ?",32
        .cdef "AZ",1
text    .text "1 LAYER 0 ON  2 LAYER 1 ON  3 SPRITES 64                        "
        .text "4 PCM ON   5 YM ON   6 PSG ON   7 FX ON                         "
        .text "SKIPPED    %,      A FRAME, IN A ROW                            "
        .text "100 FRAMES IN      MS, CORE 0       %                           "
sorry   .text "ONLY THE TWIN CAN COUNT SKIPPED FRAMES  "
onoff   .text "OOFNF "
badge   .text "********* VERA **      **  FX  **      ** TWIN **      *********"
        .enc "none"

at      asl a                                   ; Text goes to column A, row X. Y is kept
        sta row
        txa
        lsr a
        ora #>MAPB
        sta row1
        txa
        and #1
        beq at1
        lda row
        ora #$80
        sta row
at1     rts

letter  pha                                     ; Write tile A, and move on
        lda row
        sta $9F20
        lda row1
        sta $9F21
        lda #$10
        sta $9F22
        pla
        sta $9F23
        stz $9F23
        inc row
        inc row
        rts

;
;       Number, in A digits, with X of them after a point.
;
decimal sta count
        stx temp
        phy
        ldy #0
decimal1
        lda number                              ; The digits, last first, by dividing by 10
        ldx #16
        stz digit
decimal2
        asl number
        rol number+1
        rol digit
        lda digit
        cmp #10
        bcc decimal3
        sbc #10
        sta digit
        inc number
decimal3
        dex
        bne decimal2
        lda digit
        sta digits,y
        iny
        cpy count
        bne decimal1
        ldx #1                                  ; Not 0s at the start, but one before a point
decimal4
        dey
        lda digits,y
        bne decimal5
        cpx #0
        beq decimal5
        cpy temp
        beq decimal5
        lda #32
        bra decimal6
decimal5
        ldx #0
        ora #48
decimal6
        jsr letter
        cpy #0
        beq decimal9
        cpy temp
        bne decimal4
        lda #46
        jsr letter
        bra decimal4
decimal9
        ply
        rts

; *******************************************************************************************
;       Data
; *******************************************************************************************

variables
        ldx #layer0                             ; All of it on
        lda #1
variables1
        sta 0,x
        inx
        cpx #fx+1
        bne variables1
        lda #64
        sta sprites
        ldx #x0
variables2
        stz 0,x
        inx
        cpx #has+1
        bne variables2
        stz tick
        stz seen
        stz pcmwas
        lda #1
        sta down
        lda #3
        sta arp
        rts
pcmwas  .byte 0

xspeed  .for i = 0,i < 64,i += 1
        .char ((i & 1) * 2 - 1) * (1 + i % 3)
        .next
yspeed  .for i = 0,i < 64,i += 1
        .char ((i & 2) - 1) * (1 + (i % 5) / 3)
        .next
pxlow   .for i = 0,i < 64,i += 1
        .byte <((i * 211) % 570)
        .next
pxhigh  .for i = 0,i < 64,i += 1
        .byte >((i * 211) % 570)
        .next
py      .for i = 0,i < 64,i += 1
        .byte TOP/2 + (i * 67) % (LOWEST/2-TOP/2)
        .next
digits  .fill 5

;
;       Turning : 1 pixel across the screen, as the texture's X and Y in 6.9 bits, and where the first is.
;
cosine  .function n
        .endfunction int(round(512 * SCALE * cos(n * 2 * pi / TURNS))) & $FFFF
sine    .function n
        .endfunction int(round(512 * SCALE * sin(n * 2 * pi / TURNS))) & $FFFF
startx  .function n
        .endfunction int(round(256 * (32 - 32 * SCALE * (cos(n * 2 * pi / TURNS) - sin(n * 2 * pi / TURNS))))) & $FFFF
starty  .function n
        .endfunction int(round(256 * (32 - 32 * SCALE * (cos(n * 2 * pi / TURNS) + sin(n * 2 * pi / TURNS))))) & $FFFF
coslow  .byte <cosine(range(TURNS))
coshigh .byte >cosine(range(TURNS))
sinlow  .byte <sine(range(TURNS))
sinhigh .byte >sine(range(TURNS))
startxl .byte <startx(range(TURNS))
startxh .byte >startx(range(TURNS))
startyl .byte <starty(range(TURNS))
startyh .byte >starty(range(TURNS))

;
;       The PCM's chords, 16 bit stereo. Each is one time round of its notes, which are at 4, 5 and 6 times
;       that (or 2, 3 and 4, for the first : a bare fifth). Their lengths make them in tune.
;
sines   .macro                                  ; Samples, and the three
        .for i = 0,i < \1,i += 1
        .sint int(2600*sin(i*2*pi*\2/\1)+1700*sin(i*2*pi*\3/\1)+900*sin(i*2*pi*\4/\1))
        .sint int(1700*sin(i*2*pi*\2/\1)+1700*sin(i*2*pi*\3/\1)+1800*sin(i*2*pi*\4/\1))
        .next
        .endmacro
wave1   #sines 444,2,3,4                         ; A 220, E, A
wave2   #sines 1119,4,5,6                        ; F 175, A, C
wave3   #sines 747,4,5,6                         ; C 262, E, G
wave4   #sines 997,4,5,6                         ; G 196, B, D
waves5
        .align 256
letters .fill 512
