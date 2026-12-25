// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      drawing.c
//      Purpose :   The sanity check's drawing : 80 x 60 text, and two 8 bit tile layers with
//                  sprites, as 640 x 480 or 320 x 240, put on the display as 960 x 720.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A line is made as colour numbers, a byte each. Then two lines become three : each two
//      pixels are three, the middle one half of each, and the middle line half of each line. At
//      320 x 240 each pixel is just 3 x 3.
//
#include <string.h>
#include "drawing.h"

#define LEFT            (160 * DSP_BYTES_PER_PIXEL)                                 // 960 in the middle of 1280
#define WIDTH           (960 * DSP_BYTES_PER_PIXEL)

#define TEXT_MAP        (0x1B000)                                                   // 128 x 64, a character and its colours
#define TEXT_FONT       (0x1F000)                                                   // 8 x 8
#define TILE_MAP0       (0x00000)                                                   // 64 x 32, 2 bytes each
#define TILE_MAP1       (0x01000)
#define TILE_DATA       (0x02000)                                                   // 16 x 16, 8 bit : 256 bytes each
#define TILES           (128)
#define SPRITE_DATA     (0x0A000)                                                   // 64 x 64, 8 bit
#define SPRITES         (128)
#define SPRITES_A_LINE  (10)                                                        // 64 wide, in VERA's 798 clocks

uint8_t *drawRAM;                                                                   // Not videoRAM : the 65C02 programs would
                                                                                    // change the picture. It costs the same.
typedef struct { int16_t x,y; } SPRITE;

static uint32_t *palette,*halfPalette;                                              // $RRGGBB, and half of each
static uint32_t *palette16;                                                         // 5, 6 and 5 bits, in both halves
static uint32_t *nibble;                                                            // 4 bits as 4 bytes, 0 or $FF
static uint8_t *lines[2];                                                           // The two being made (each from 64)
static uint8_t *layers[2];                                                          // A line of each layer's whole tiles
static uint8_t *padded;                                                             // A sprite's row, with 0s round it
static SPRITE sprites[SPRITES];

static uint8_t *_Aligned(int size) {                                                // For the 128 bit registers
    return (uint8_t *)(((uintptr_t)MCAllocateInternal(size + 64) + 63) & ~63);
}

/**
 * @brief      Tables, and the colours.
 */
void DRWInitialise(void) {
    palette = MCAllocateInternal(256 * 4);
    halfPalette = MCAllocateInternal(256 * 4);
    palette16 = MCAllocateInternal(256 * 4);
    nibble = MCAllocateInternal(16 * 4);
    drawRAM = _Aligned(VRAM_SIZE);                                                  // (The vector loads need it.)
#ifndef RUNTIME
    SCLInitialise();
#endif
    for (int i = 0;i < 2;i++) {                                                     // (Room for a sprite off the end.)
        lines[i] = _Aligned(640 + 192);
        layers[i] = _Aligned(640 + 64);
    }
    padded = _Aligned(128);
    for (int i = 0;i < 256;i++) {
        int r = (i >> 5) * 36,g = ((i >> 2) & 7) * 36,b = (i & 3) * 85;
        if (i < 16) {                                                               // The C64's, about
            static const uint32_t c64[16] = { 0x000000,0xFFFFFF,0x880000,0xAAFFEE,0xCC44CC,0x00CC55,0x0000AA,0xEEEE77,
                                              0xDD8855,0x664400,0xFF7777,0x333333,0x777777,0xAAFF66,0x0088FF,0xBBBBBB };
            r = c64[i] >> 16;g = (c64[i] >> 8) & 255;b = c64[i] & 255;
        }
        palette[i] = (r << 16) | (g << 8) | b;
        halfPalette[i] = (palette[i] >> 1) & 0x7F7F7F;
        palette16[i] = (((r & 255) >> 3) << 11 | ((g & 255) >> 2) << 5 | (b & 255) >> 3) * 0x10001;
    }
    for (int i = 0;i < 16;i++) {
        nibble[i] = ((i & 8) ? 0xFF : 0) | ((i & 4) ? 0xFF00 : 0) | ((i & 2) ? 0xFF0000 : 0) | ((i & 1) ? 0xFF000000 : 0);
    }
}

/**
 * @brief      Put a picture in the video RAM drawn from.
 */
void DRWSetUp(PICTURE picture) {
    uint32_t seed = 1;
    if (picture == PICTURE_TEXT) {
        static const char *text = "The quick brown fox jumps over the lazy dog. 0123456789 READY. LOAD \"*\",8,1 ";
        int size = strlen(text);
        memset(drawRAM + TEXT_FONT,0,0x800);
        for (int c = 0x20;c < 0x80;c++) {                                           // The 5 x 7 font, its columns to rows
            for (int x = 0;x < 5;x++) {
                for (int y = 0;y < 7;y++) {
                    if (commonFont[(c - 0x20) * 5 + x] & (1 << y)) drawRAM[TEXT_FONT + c * 8 + y] |= 0x40 >> x;
                }
            }
        }
        for (int y = 0;y < 60;y++) {
            for (int x = 0;x < 80;x++) {
                uint8_t *p = drawRAM + TEXT_MAP + (y * 128 + x) * 2;
                p[0] = text[(x + y * 7) % size];
                p[1] = (y < 30) ? 0x61 : (((y & 15) << 4) | (((y & 15) == 1) ? 0 : 1)); // X16 blue, then others
            }
        }
        return;
    }
    for (int i = 0;i < 64 * 32;i++) {
        drawRAM[TILE_MAP0 + i * 2] = i % TILES;drawRAM[TILE_MAP0 + i * 2 + 1] = 0;
        drawRAM[TILE_MAP1 + i * 2] = (i * 7) % TILES;drawRAM[TILE_MAP1 + i * 2 + 1] = 0;
    }
    for (int i = 0;i < TILES * 256;i++) {                                           // A quarter of each is see through, in
        seed = seed * 1103515245 + 12345;                                           // no order : the worst.
        drawRAM[TILE_DATA + i] = ((seed >> 16) & 3) ? 16 + (i >> 8) + ((seed >> 20) & 3) : 0;
    }
    for (int i = 0;i < 4 * 4096;i++) {
        int x = (i & 63) - 32,y = ((i >> 6) & 63) - 32;
        drawRAM[SPRITE_DATA + i] = (x * x + y * y < 1024 && (i % 5) != 0) ? 0x80 + (i >> 8) : 0;
    }
}

/**
 * @brief      Change the top line of the text.
 */
void DRWLabel(const char *text) {
    int size = strlen(text);
    for (int x = 0;x < 80;x++) drawRAM[TEXT_MAP + x * 2] = (x < size) ? text[x] : ' ';
}

static void KEEPINRAM(_TextLine(uint8_t *line,int y)) {
    const uint8_t *map = drawRAM + TEXT_MAP + (y >> 3) * 256;
    const uint8_t *font = drawRAM + TEXT_FONT + (y & 7);
    uint32_t *to = (uint32_t *)line;
    for (int i = 0;i < 80;i++) {
        uint32_t bits = font[map[0] * 8],back = (map[1] >> 4) * 0x01010101;
        uint32_t change = back ^ ((map[1] & 15) * 0x01010101);
        to[0] = back ^ (change & nibble[bits >> 4]);
        to[1] = back ^ (change & nibble[bits & 15]);
        to += 2;map += 2;
    }
}

//
//      A line of 16 x 16 tiles, from any pixel. The first layer is put there as it is, and the
//      second one where it isn't 0. A tile's bytes are aligned, and the line only if the scroll
//      is a multiple of 4, but the P4 can write a word anywhere.
//
static inline __attribute__((always_inline)) void _TileLine(uint8_t *line,int width,uint32_t mapAt,int x,int y,bool over) {
    const uint8_t *map = drawRAM + mapAt + ((y >> 4) & 31) * 128;
    int row = (y & 15) * 16;
    uint8_t *to = line - (x & 15),*end = line + width;                              // (The line has room before it.)
    int column = x >> 4;
    while (to < end) {
        const uint8_t *entry = map + (column++ & 63) * 2;
        int flip = (entry[1] & 8) ? 0xF0 : 0;
        const uint32_t *from = (const uint32_t *)(drawRAM + TILE_DATA + (entry[0] | ((entry[1] & 3) << 8)) * 256 + (row ^ flip));
        for (int i = 0;i < 4;i++,to += 4) {
            uint32_t p = from[i];
            if (!over) { *(uint32_t *)to = p;continue; }
            if (p == 0) continue;
            uint32_t some = ((p & 0x7F7F7F7F) + 0x7F7F7F7F) | p;                     // Bit 7 of each that isn't 0
            uint32_t mask = ((some >> 7) & 0x01010101) * 0xFF;
            *(uint32_t *)to = (*(uint32_t *)to & ~mask) | p;
        }
    }
}

static void _SpriteLine(uint8_t *line,int width,int y) {
    int drawn = 0;
    for (int i = 0;i < SPRITES && drawn < SPRITES_A_LINE;i++) {                     // Every one is looked at.
        int row = y - sprites[i].y;
        if (row < 0 || row >= 64) continue;
        drawn++;
        if (sprites[i].x >= width) continue;
        const uint32_t *from = (const uint32_t *)(drawRAM + SPRITE_DATA + (i & 3) * 4096 + row * 64);
        uint8_t *to = line + sprites[i].x;
        for (int j = 0;j < 16;j++,to += 4) {
            uint32_t p = from[j];
            if (p == 0) continue;
            uint32_t some = ((p & 0x7F7F7F7F) + 0x7F7F7F7F) | p;
            uint32_t mask = ((some >> 7) & 0x01010101) * 0xFF;
            *(uint32_t *)to = (*(uint32_t *)to & ~mask) | p;
        }
    }
}

#ifndef RUNTIME
//
//      The same, 16 pixels at a time. Each layer's tiles are copied whole to an aligned line of
//      its own, then the two are merged, each from where its scroll says. esp.ld.128.usar.ip
//      loads the 16 bytes an address is in, and notes where in them it is, and esp.src.q takes
//      16 bytes from there out of two of those. They only take some registers for addresses,
//      and the compiler has no name for those, so each is put in one that will do (INREGISTER).
//
#define INREGISTER(name,where,value) register uint8_t *name __asm__(where) = (uint8_t *)(value)

static inline __attribute__((always_inline)) void _GatherTiles(uint8_t *to,int width,uint32_t mapAt,int x,int y) {
    const uint8_t *map = drawRAM + mapAt + ((y >> 4) & 31) * 128;
    int row = (y & 15) * 16,column = x >> 4;
    for (int n = width / 16 + 1;n > 0;n--) {
        const uint8_t *entry = map + (column++ & 63) * 2;
        const uint8_t *from = drawRAM + TILE_DATA + (entry[0] | ((entry[1] & 3) << 8)) * 256 + (row ^ ((entry[1] & 8) ? 0xF0 : 0));
        INREGISTER(t,"a0",to);INREGISTER(f,"a1",from);
        __asm__ __volatile__(
            "esp.vld.128.ip     q0,%[from],0    \n"
            "esp.vst.128.ip     q0,%[to],16     \n"
            : [to] "+r" (t),[from] "+r" (f) : : "memory");
        to += 16;
    }
}

static inline __attribute__((always_inline)) void _Merge(uint8_t *to,const uint8_t *under,const uint8_t *over,int width) {
    uint8_t *end = to + width;                                                      // (A multiple of 32)
    INREGISTER(t,"a0",to);INREGISTER(a,"a1",under);INREGISTER(b,"a2",over);
    __asm__ __volatile__(
        "esp.zero.q             q7              \n"
        "esp.vld.128.ip         q0,%[a],16      \n"
        "esp.vld.128.ip         q1,%[b],16      \n"
        "1:                                     \n"
        "esp.ld.128.usar.ip     q2,%[a],16      \n"
        "esp.src.q              q0,q0,q2        \n"
        "esp.ld.128.usar.ip     q3,%[b],16      \n"
        "esp.src.q              q1,q1,q3        \n"
        "esp.vcmp.eq.u8         q4,q1,q7        \n"
        "esp.andq               q0,q0,q4        \n"
        "esp.orq                q0,q0,q1        \n"
        "esp.vst.128.ip         q0,%[to],16     \n"
        "esp.ld.128.usar.ip     q0,%[a],16      \n"
        "esp.src.q              q2,q2,q0        \n"
        "esp.ld.128.usar.ip     q1,%[b],16      \n"
        "esp.src.q              q3,q3,q1        \n"
        "esp.vcmp.eq.u8         q4,q3,q7        \n"
        "esp.andq               q2,q2,q4        \n"
        "esp.orq                q2,q2,q3        \n"
        "esp.vst.128.ip         q2,%[to],16     \n"
        "bltu                   %[to],%[end],1b \n"
        : [to] "+r" (t),[a] "+r" (a),[b] "+r" (b) : [end] "r" (end) : "memory");
}

static void KEEPINRAM(_SpriteLineFast(uint8_t *line,int width,int y)) {
    int drawn = 0;
    for (int i = 0;i < SPRITES && drawn < SPRITES_A_LINE;i++) {
        int row = y - sprites[i].y;
        if (row < 0 || row >= 64) continue;
        drawn++;
        int x = sprites[i].x;
        if (x >= width) continue;
        const uint8_t *from = drawRAM + SPRITE_DATA + (i & 3) * 4096 + row * 64;
        uint8_t *pad = padded + 16,*to = line + (x & ~15);
        const uint8_t *shifted = padded + 16 - (x & 15);
        {
        INREGISTER(p,"a0",pad);INREGISTER(f,"a1",from);
        __asm__ __volatile__(                                                       // Into the middle of the 0s
            "esp.vld.128.ip     q0,%[from],16   \n"
            "esp.vld.128.ip     q1,%[from],16   \n"
            "esp.vld.128.ip     q2,%[from],16   \n"
            "esp.vld.128.ip     q3,%[from],16   \n"
            "esp.vst.128.ip     q0,%[pad],16    \n"
            "esp.vst.128.ip     q1,%[pad],16    \n"
            "esp.vst.128.ip     q2,%[pad],16    \n"
            "esp.vst.128.ip     q3,%[pad],16    \n"
            : [from] "+r" (f),[pad] "+r" (p) : : "memory");
        }
        #define SPRITE16(this,next)                                                                         \
            "esp.ld.128.usar.ip q" #next ",%[from],16           \n"                                        \
            "esp.src.q          q" #this ",q" #this ",q" #next "\n"                                        \
            "esp.vld.128.ip     q5,%[to],0                      \n"                                        \
            "esp.vcmp.eq.u8     q4,q" #this ",q7                \n"                                        \
            "esp.andq           q5,q5,q4                        \n"                                        \
            "esp.orq            q5,q5,q" #this "                \n"                                        \
            "esp.vst.128.ip     q5,%[to],16                     \n"
        INREGISTER(t,"a0",to);INREGISTER(f,"a1",shifted);
        __asm__ __volatile__(
            "esp.zero.q         q7              \n"
            "esp.vld.128.ip     q0,%[from],16   \n"
            SPRITE16(0,1) SPRITE16(1,0) SPRITE16(0,1) SPRITE16(1,0) SPRITE16(0,1)
            : [from] "+r" (f),[to] "+r" (t) : : "memory");
    }
}

static void KEEPINRAM(_WorstLineFast(uint8_t *line,int width,int y,int scroll)) {
    _GatherTiles(layers[0],width,TILE_MAP0,scroll,y);
    _GatherTiles(layers[1],width,TILE_MAP1,scroll * 2,y + scroll);
    _Merge(line,layers[0] + (scroll & 15),layers[1] + ((scroll * 2) & 15),width);
    _SpriteLineFast(line,width,y);
}
#endif

//
//      640 colour numbers to 960 pixels : 8 at a time become 12, in 9 words.
//
static inline __attribute__((always_inline)) void _Widen(uint32_t *to,const uint8_t *from,bool mixed) {
    for (int i = 0;i < 80;i++,from += 8,to += 9) {
        uint32_t a = palette[from[0]],c = palette[from[1]],d = palette[from[2]],f = palette[from[3]];
        uint32_t b = mixed ? halfPalette[from[0]] + halfPalette[from[1]] : a;
        uint32_t e = mixed ? halfPalette[from[2]] + halfPalette[from[3]] : d;
        to[0] = a | (b << 24);
        to[1] = (b >> 8) | (c << 16);
        to[2] = (c >> 16) | (d << 8);
        to[3] = e | (f << 24);
        uint32_t f8 = f >> 8;
        a = palette[from[4]];c = palette[from[5]];d = palette[from[6]];f = palette[from[7]];
        b = mixed ? halfPalette[from[4]] + halfPalette[from[5]] : a;
        e = mixed ? halfPalette[from[6]] + halfPalette[from[7]] : d;
        to[4] = f8 | (a << 16);
        to[5] = (a >> 16) | (b << 8);
        to[6] = c | (d << 24);
        to[7] = (d >> 8) | (e << 16);
        to[8] = (e >> 16) | (f << 8);
    }
}

static void KEEPINRAM(_WidenMixed(uint32_t *to,const uint8_t *from)) { _Widen(to,from,true); }
static void KEEPINRAM(_WidenCopied(uint32_t *to,const uint8_t *from)) { _Widen(to,from,false); }

//
//      Half of each of two rows. The P4 has 128 bit registers : see chapter 4 of its manual. Each
//      byte is halved by shifting whole words, then taking off the bit from the one above.
//
#ifdef RUNTIME
static void _Between(uint32_t *to,const uint32_t *a,const uint32_t *b) {
    for (int i = 0;i < WIDTH / 4;i++) to[i] = ((a[i] >> 1) & 0x7F7F7F7F) + ((b[i] >> 1) & 0x7F7F7F7F);
}
#else
static void KEEPINRAM(_Between(uint32_t *to,const uint32_t *a,const uint32_t *b)) {
    static const uint32_t __attribute__((aligned(16))) mask[4] = { 0x7F7F7F7F,0x7F7F7F7F,0x7F7F7F7F,0x7F7F7F7F };
    const uint32_t *m = mask,*end = to + WIDTH / 4;
    uint32_t one = 1;
    INREGISTER(t,"a0",to);INREGISTER(p,"a1",a);INREGISTER(q,"a2",b);INREGISTER(k,"a3",m);
    __asm__ __volatile__(
        "esp.movx.w.sar     %[one]              \n"
        "esp.vld.128.ip     q7,%[m],0           \n"
        "1:                                     \n"
        "esp.vld.128.ip     q0,%[a],16          \n"
        "esp.vld.128.ip     q1,%[b],16          \n"
        "esp.vld.128.ip     q2,%[a],16          \n"
        "esp.vld.128.ip     q3,%[b],16          \n"
        "esp.vsr.u32        q0,q0               \n"
        "esp.vsr.u32        q1,q1               \n"
        "esp.vsr.u32        q2,q2               \n"
        "esp.vsr.u32        q3,q3               \n"
        "esp.andq           q0,q0,q7            \n"
        "esp.andq           q1,q1,q7            \n"
        "esp.andq           q2,q2,q7            \n"
        "esp.andq           q3,q3,q7            \n"
        "esp.vadd.u8        q0,q0,q1            \n"
        "esp.vadd.u8        q2,q2,q3            \n"
        "esp.vst.128.ip     q0,%[to],16         \n"
        "esp.vst.128.ip     q2,%[to],16         \n"
        "bltu               %[to],%[end],1b     \n"
        : [to] "+r" (t),[a] "+r" (p),[b] "+r" (q),[m] "+r" (k)
        : [end] "r" (end),[one] "r" (one) : "memory");
}
#endif

static void KEEPINRAM(_OutputTwo(int y,SCALING scaling)) {                          // Lines y and y+1 (y is even)
    uint8_t *top = DSPRowBuffer(),*bottom = DSPRowBuffer();
    int row = y * 3 / 2;
    if (scaling == SCALE_MIXED) {
        uint8_t *middle = DSPRowBuffer();
        _WidenMixed((uint32_t *)(top + LEFT),lines[0] + 64);
        _WidenMixed((uint32_t *)(bottom + LEFT),lines[1] + 64);
        _Between((uint32_t *)(middle + LEFT),(uint32_t *)(top + LEFT),(uint32_t *)(bottom + LEFT));
        DSPRowOutput(top,LEFT,WIDTH,row,1);
        DSPRowOutput(middle,LEFT,WIDTH,row + 1,1);
        DSPRowOutput(bottom,LEFT,WIDTH,row + 2,1);
    } else {
        _WidenCopied((uint32_t *)(top + LEFT),lines[0] + 64);
        _WidenCopied((uint32_t *)(bottom + LEFT),lines[1] + 64);
        DSPRowOutput(top,LEFT,WIDTH,row,2);
        DSPRowOutput(bottom,LEFT,WIDTH,row + 2,1);
    }
}

static void KEEPINRAM(_OutputLow(int y)) {                                          // 320 across : 4 pixels are 9 words
    uint8_t *row = DSPRowBuffer(),*from = lines[0] + 64;
    uint32_t *to = (uint32_t *)(row + LEFT);
    for (int i = 0;i < 80;i++,from += 4,to += 9) {
        uint32_t a = palette[from[0]],b = palette[from[1]],c = palette[from[2]],d = palette[from[3]];
        to[0] = a | (a << 24);to[1] = (a >> 8) | (a << 16);to[2] = (a >> 16) | (b << 8);
        to[3] = b | (b << 24);to[4] = (b >> 8) | (c << 16);to[5] = (c >> 16) | (c << 8);
        to[6] = c | (d << 24);to[7] = (d >> 8) | (d << 16);to[8] = (d >> 16) | (d << 8);
    }
    DSPRowOutput(row,LEFT,WIDTH,y * 3,3);
}

static void _WorstLine(uint8_t *line,int width,int y,int scroll) {
    _TileLine(line,width,TILE_MAP0,scroll,y,false);
    _TileLine(line,width,TILE_MAP1,scroll * 2,y + scroll,true);
    _SpriteLine(line,width,y);
}

static void KEEPINRAM(_MakeLine(PICTURE picture,uint8_t *line,int width,int y,int scroll)) {
    if (picture == PICTURE_TEXT) _TextLine(line,y);
    if (picture == PICTURE_WORST || picture == PICTURE_WORST_LOW) {
#ifdef RUNTIME
        _WorstLine(line,width,y,scroll);
#else
        _WorstLineFast(line,width,y,scroll);
#endif
    }
}

#ifndef RUNTIME
//
//      Does the quick way make the same lines as the plain one ?
//
static void _CheckFast(void) {
    int wrong = 0;
    DRWSetUp(PICTURE_WORST);
    for (int scroll = 0;scroll < 40;scroll++) {
        for (int i = 0;i < SPRITES;i++) {
            sprites[i].x = ((i % 10) * 64 + scroll * (1 + i % 3)) % 640;sprites[i].y = (i / 10) * 64;
        }
        for (int y = scroll % 7;y < 480;y += 7) {
            _WorstLine(lines[0] + 64,640,y,scroll);
            _WorstLineFast(lines[1] + 64,640,y,scroll);
            if (memcmp(lines[0] + 64,lines[1] + 64,640) != 0) wrong++;
        }
    }
    LOG("DRAW quick lines %s (%d wrong)",wrong ? "FAILED" : "ok",wrong);
}
#endif

#ifdef RUNTIME
#define HARDWARE        SCALE_MIXED                                                 // (The PC has no scaler to use.)
#else
#define HARDWARE        SCALE_HARDWARE

static void KEEPINRAM(_StripLine(uint32_t *to,const uint8_t *from)) {               // 640 pixels, two at a time
    for (int i = 0;i < 80;i++,to += 4,from += 8) {
        to[0] = (palette16[from[0]] & 0xFFFF) | (palette16[from[1]] << 16);
        to[1] = (palette16[from[2]] & 0xFFFF) | (palette16[from[3]] << 16);
        to[2] = (palette16[from[4]] & 0xFFFF) | (palette16[from[5]] << 16);
        to[3] = (palette16[from[6]] & 0xFFFF) | (palette16[from[7]] << 16);
    }
}

static void KEEPINRAM(_HardwareFrame(PICTURE picture,int scroll)) {
    for (int y = 0;y < 480;y += SCL_LINES) {
        uint16_t *strip = SCLStrip();
        for (int i = 0;i < SCL_LINES;i++) {
            _MakeLine(picture,lines[0] + 64,640,y + i,scroll);
            _StripLine((uint32_t *)(strip + i * 640),lines[0] + 64);
        }
        SCLSend(y);
    }
}
#endif

/**
 * @brief      Draw a frame.
 */
void KEEPINRAM(DRWFrame(PICTURE picture,SCALING scaling,int scroll)) {
    bool low = picture == PICTURE_WORST_LOW;
    int height = low ? 240 : 480,width = low ? 320 : 640;
    for (int i = 0;i < SPRITES;i++) {                                               // Rows of 10, moving
        sprites[i].x = ((i % 10) * 64 + scroll * (1 + i % 3)) % width;
        sprites[i].y = (i / 10) * 64;
    }
    if (low) {
        for (int y = 0;y < 240;y++) {
            _MakeLine(picture,lines[0] + 64,width,y,scroll);
            _OutputLow(y);
        }
#ifndef RUNTIME
    } else if (scaling == SCALE_HARDWARE) {
        _HardwareFrame(picture,scroll);
#endif
    } else {
        for (int y = 0;y < 480;y += 2) {
            _MakeLine(picture,lines[0] + 64,width,y,scroll);
            _MakeLine(picture,lines[1] + 64,width,y + 1,scroll);
            _OutputTwo(y,scaling);
        }
    }
}

//
//      The processor's part of widening and mixing, and is the mixing right ?
//
static void _TimeParts(void) {
    uint8_t *rows = MCAllocateInternal(DSP_STRIDE * 3 + 64);
    uint32_t *a = (uint32_t *)(((uintptr_t)rows + 63) & ~63),*b = a + DSP_STRIDE / 4,*c = b + DSP_STRIDE / 4;
    for (int i = 0;i < 640;i++) { lines[0][64 + i] = i * 7;lines[1][64 + i] = i * 13; }
    uint64_t start = COMClockMicroseconds();
    for (int i = 0;i < 4800;i++) _WidenMixed(i & 1 ? a : b,lines[i & 1] + 64);
    uint32_t mixed = COMClockMicroseconds() - start;
    start = COMClockMicroseconds();
    for (int i = 0;i < 2400;i++) _Between(c,a,b);
    uint32_t between = COMClockMicroseconds() - start;
    bool ok = true;
    for (int i = 0;i < WIDTH / 4;i++) ok &= c[i] == ((a[i] >> 1) & 0x7F7F7F7F) + ((b[i] >> 1) & 0x7F7F7F7F);
    start = COMClockMicroseconds();
    for (int i = 0;i < 4800;i++) _WidenCopied(i & 1 ? a : b,lines[i & 1] + 64);
    uint32_t copied = COMClockMicroseconds() - start;
    LOG("DRAW in microseconds a frame : widening mixed %u, copied %u, mixing lines %u (%s)",
                    (unsigned)mixed / 10,(unsigned)copied / 10,(unsigned)between / 10,ok ? "ok" : "FAILED");
}

/**
 * @brief      Time each picture, making its lines alone, and all of it.
 */
void DRWTime(void) {
    static const struct { const char *name;PICTURE picture;SCALING scaling; } tests[] = {
        { "display alone, scaler",PICTURE_NONE,HARDWARE },
        { "80 x 60 text, scaler",PICTURE_TEXT,HARDWARE },
        { "worst 640 x 480, scaler",PICTURE_WORST,HARDWARE },
        { "worst 320 x 240",PICTURE_WORST_LOW,SCALE_COPIED },
    };
    _TimeParts();
#ifndef RUNTIME
    _CheckFast();
#endif
    for (int t = 0;t < 4;t++) {
        PICTURE picture = tests[t].picture;
        bool low = picture == PICTURE_WORST_LOW;
        DRWSetUp(picture);
        DRWFrame(picture,tests[t].scaling,0);
        uint64_t start = COMClockMicroseconds();
        for (int i = 0;i < 30;i++) {
            for (int y = 0;y < (low ? 240 : 480);y++) _MakeLine(picture,lines[0] + 64,low ? 320 : 640,y,i);
        }
        uint32_t make = (COMClockMicroseconds() - start) / 30;
        start = COMClockMicroseconds();
        for (int i = 0;i < 30;i++) DRWFrame(picture,tests[t].scaling,i);
        uint32_t all = (COMClockMicroseconds() - start) / 30;
        LOG("DRAW %-24s %2u.%02u ms a frame, %2u.%02u of it making the lines",tests[t].name,
                    (unsigned)all / 1000,(unsigned)all % 1000 / 10,(unsigned)make / 1000,(unsigned)make % 1000 / 10);
    }
}
