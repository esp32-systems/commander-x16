// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      vera_draw.c
//      Purpose :   VERA's drawing : a line of its layers and sprites, as colour numbers.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      From VERA's source : layer_renderer.v, sprite_renderer.v and composer.v.
//
//      Each layer is drawn into a line of its own, whole tiles, starting up to 15 pixels early. They
//      are then put together from the bottom : sprites of depth 1, layer 0, sprites of depth 2, layer
//      1, sprites of depth 3. Where two sprites of the same depth overlap, the first is on top, so
//      they are drawn last to first. (VERA keeps only the pixel of the greatest depth : that comes to
//      the same thing.)
//
//      What kind each layer is, and where, is taken once a frame. Only the scrolling, the colours'
//      offset, and which layers are on are looked at for each line.
//

#include <string.h>
#include <stdlib.h>
#include "vera_draw.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif
#ifdef _WIN32
#include <malloc.h>
#define aligned_alloc(align,size) _aligned_malloc(size,align)                       // (It is never freed.)
#endif

#define MASK            (VERA_RAM_SIZE - 1)
#define MARGIN          (64)                                                        // Room at each side of a line
#define LINE_SIZE       (MARGIN + 640 + MARGIN)
#define ALL(b)          ((uint32_t)(b) * 0x01010101u)                               // A byte, 4 times
#define SPRITE_CLOCKS   (798)                                                       // Time for a line's sprites

#define INLINE          static inline __attribute__((always_inline))

typedef struct LAYER {
    void (*draw)(struct LAYER *l,uint8_t *to,int x,int y);                          // NULL for a bitmap
    uint32_t map,tiles;                                                             // Addresses
    int columns,rows;                                                               // The map's, less 1
    int columnShift;                                                                // log2 of its width
    int depth;                                                                      // log2 of the bits in a pixel
    int widthShift,heightShift;                                                     // log2 of a tile's
    bool more;                                                                      // T256C
    bool bitmap;
    int stride;                                                                     // A bitmap line's bytes
} LAYER;

typedef struct {
    uint32_t address;
    int16_t x,y;                                                                    // x can be less than 0
    uint8_t width,height,depth,offset;                                              // offset is in the top 4 bits
    bool bytes,flipX,flipY;
} SPRITE;

static LAYER layers[2];
static SPRITE sprites[128];
static uint8_t attributes[1024];                                                    // As written
static uint8_t order[128];                                                          // Those that are on, in order
static int sprites_on = 0;
static bool sprites_changed = true;

static uint8_t *layerLine[2],*line,*row;
static uint32_t *nibbles;                                                           // 4 bits as 4 bytes, 0 or $FF
static uint32_t *pairs;                                                             // 4 pixels of 2 bits, as bytes
static uint16_t *halves;                                                            // 2 of 4 bits
static int width = 640;                                                             // Of the line, before it's scaled

static void *_Allocate(int size) {
    #ifdef RUNTIME
    void *p = aligned_alloc(64,(size + 63) & ~63);
    #else
    void *p = heap_caps_aligned_alloc(64,size,MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    #endif
    if (p != NULL) memset(p,0,size);
    return p;
}

/**
 * @brief      Allocate the lines, and make the tables.
 *
 * @return     false if there's no memory.
 */
bool VERADrawInitialise(void) {
    layerLine[0] = _Allocate(LINE_SIZE);layerLine[1] = _Allocate(LINE_SIZE);
    line = _Allocate(LINE_SIZE);row = _Allocate(128);
    nibbles = _Allocate(16 * 4);pairs = _Allocate(256 * 4);halves = _Allocate(256 * 2);
    if (!layerLine[0] || !layerLine[1] || !line || !row || !nibbles || !pairs || !halves) return false;
    for (int i = 0;i < 16;i++) {
        nibbles[i] = ((i & 8) ? 0xFF : 0) | ((i & 4) ? 0xFF00 : 0) | ((i & 2) ? 0xFF0000 : 0) | ((i & 1) ? 0xFF000000 : 0);
    }
    for (int i = 0;i < 256;i++) {
        pairs[i] = (i >> 6) | ((i >> 4) & 3) << 8 | ((i >> 2) & 3) << 16 | (uint32_t)(i & 3) << 24;
        halves[i] = (i >> 4) | (i & 15) << 8;
    }
    return true;
}

// *******************************************************************************************
//
//                                          Tiles
//
// *******************************************************************************************

INLINE uint32_t _Reverse(uint32_t p) { return __builtin_bswap32(p); }               // 4 pixels, the other way round

//
//      Add a colour offset to 4 pixels, of 0 to 15. 0 is left alone.
//
INLINE uint32_t _Offset(uint32_t p,uint32_t offset) {
    return p | (((p + ALL(15)) >> 4) & ALL(1)) * offset;
}

//
//      The same for 8 bit pixels, only some of which may be 1 to 15.
//
INLINE uint32_t _OffsetBytes(uint32_t p,uint32_t offset) {
    const uint32_t high = ((((p >> 4) & ALL(15)) + ALL(15)) >> 4) & ALL(1);         // 1 for each over 15
    const uint32_t low = (((p & ALL(15)) + ALL(15)) >> 4) & ALL(1);                 // and that has bits below that
    return p | (low & ~high) * offset;
}

/**
 * @brief      A line of tiles. This is compiled for each kind.
 *
 * @param      l      The layer
 * @param      to     Where, with room for a tile over
 * @param[in]  x,y    Where in the map
 * @param[in]  depth  log2 of the bits in a pixel, 0-3
 * @param[in]  wide   16 pixels across, not 8
 */
INLINE void _Tiles(LAYER *l,uint8_t *out,int x,int y,const int depth,const bool wide) {
    const int shift = wide ? 4 : 3;
    const int bytes = (1 << depth) << (shift - 3);                                  // In a tile's line
    const uint32_t mapRow = l->map + ((((y >> l->heightShift) & l->rows) << l->columnShift) << 1);
    const int inTile = y & ((1 << l->heightShift) - 1),flipped = inTile ^ ((1 << l->heightShift) - 1);
    const int size = bytes << l->heightShift;
    const uint8_t *ram = vera.ram;
    const uint32_t more = l->more ? 0x80 : 0;
    uint32_t *to = (uint32_t *)out;
    int column = x >> shift;
    for (int n = (width >> shift) + 1;n > 0;n--,column++) {
        const uint8_t *entry = ram + ((mapRow + ((column & l->columns) << 1)) & MASK);
        const uint32_t a = entry[0],b = entry[1];
        if (depth == 0) {
            const uint8_t *from = ram + ((l->tiles + a * size + inTile * bytes) & MASK);
            const uint32_t back = more ? 0 : ALL(b >> 4),change = back ^ (more ? ALL(b) : ALL(b & 15));
            for (int i = 0;i < bytes;i++,to += 2) {
                to[0] = back ^ (change & nibbles[from[i] >> 4]);
                to[1] = back ^ (change & nibbles[from[i] & 15]);
            }
            continue;
        }
        const uint8_t *from = ram + ((l->tiles + (a | (b & 3) << 8) * size + ((b & 8) ? flipped : inTile) * bytes) & MASK);
        const uint32_t offset = (b & 0xF0) | more;
        const int words = 1 << (shift - 2);
        const bool flipX = (b & 4) != 0;
        if (depth == 1) {
            for (int i = 0;i < words;i++) {
                const uint32_t p = flipX ? _Reverse(pairs[from[words - 1 - i]]) : pairs[from[i]];
                *to++ = _Offset(p,offset);
            }
        } else if (depth == 2) {
            const uint16_t *f = (const uint16_t *)from;
            for (int i = 0;i < words;i++) {
                const uint32_t v = flipX ? f[words - 1 - i] : f[i];
                uint32_t p = halves[v & 255] | (uint32_t)halves[v >> 8] << 16;
                if (flipX) p = _Reverse(p);
                *to++ = _Offset(p,offset);
            }
        } else {
            const uint32_t *f = (const uint32_t *)from;
            #ifndef RUNTIME
            if (wide && !flipX && offset == 0) {                                    // 16 at once, if they are in line
                if (((uintptr_t)to & 15) == 0) {
                    register uint8_t *t __asm__("a0") = (uint8_t *)to;
                    register uint8_t *r __asm__("a1") = (uint8_t *)from;
                    __asm__ __volatile__(
                        "esp.vld.128.ip     q0,%[from],0    \n"
                        "esp.vst.128.ip     q0,%[to],16     \n"
                        : [to] "+r" (t),[from] "+r" (r) : : "memory");
                    to += 4;
                    continue;
                }
            }
            #endif
            for (int i = 0;i < words;i++) {
                const uint32_t p = flipX ? _Reverse(f[words - 1 - i]) : f[i];
                *to++ = (offset == 0) ? p : _OffsetBytes(p,offset);
            }
        }
    }
}

#define TILES(name,depth,wide) \
    static void KEEPINRAM(name)(LAYER *l,uint8_t *to,int x,int y) { _Tiles(l,to,x,y,depth,wide); }

TILES(_Tiles1x8,0,false)    TILES(_Tiles1x16,0,true)
TILES(_Tiles2x8,1,false)    TILES(_Tiles2x16,1,true)
TILES(_Tiles4x8,2,false)    TILES(_Tiles4x16,2,true)
TILES(_Tiles8x8,3,false)    TILES(_Tiles8x16,3,true)

static void (*const tileKinds[4][2])(LAYER *l,uint8_t *to,int x,int y) = {
    { _Tiles1x8,_Tiles1x16 },{ _Tiles2x8,_Tiles2x16 },{ _Tiles4x8,_Tiles4x16 },{ _Tiles8x8,_Tiles8x16 }
};

// *******************************************************************************************
//
//                                          Bitmaps
//
// *******************************************************************************************

/**
 * @brief      A line of a bitmap. It carries on through memory if the line is wider than it is.
 *
 * @param[in]  offset  The colours', in the top 4 bits
 *
 * @return     The pixels : in video RAM itself, if they are as they should be there.
 */
static const uint8_t *KEEPINRAM(_Bitmap)(LAYER *l,uint8_t *out,int y,uint32_t offset) {
    uint32_t at = (l->tiles + y * l->stride) & MASK;
    const uint8_t *ram = vera.ram;
    uint32_t *to = (uint32_t *)out;
    const int bytes = (width << l->depth) >> 3;
    if (l->more) offset |= 0x80;
    if (l->depth == 3 && offset == 0 && at + width + 16 <= VERA_RAM_SIZE) return ram + at;
    switch (l->depth) {
        case 0:                                                                     // Colours 0 and 1, whatever the offset
            for (int i = 0;i < bytes;i++,to += 2) {
                const uint8_t b = ram[at++ & MASK];
                to[0] = nibbles[b >> 4] & ALL(1);to[1] = nibbles[b & 15] & ALL(1);
            }
            break;
        case 1:
            for (int i = 0;i < bytes;i++) *to++ = _Offset(pairs[ram[at++ & MASK]],offset);
            break;
        case 2:
            for (int i = 0;i < bytes;i += 2,at += 2) {
                *to++ = _Offset(halves[ram[at & MASK]] | (uint32_t)halves[ram[(at + 1) & MASK]] << 16,offset);
            }
            break;
        case 3:
            for (int i = 0;i < bytes;i += 4,at += 4) *to++ = _OffsetBytes(*(const uint32_t *)(ram + (at & MASK)),offset);
            break;
    }
    return out;
}

// *******************************************************************************************
//
//                                  Putting lines together
//
// *******************************************************************************************

#ifdef RUNTIME

INLINE uint32_t _Mask(uint32_t p) {                                                 // $FF for each byte that isn't 0
    const uint32_t some = ((p & ALL(0x7F)) + ALL(0x7F)) | p;
    return ((some >> 7) & ALL(1)) * 0xFF;
}

/**
 * @brief      One line over another. NULL under is nothing there.
 */
static void _Merge(uint8_t *to,const uint8_t *under,const uint8_t *over,int count) {
    for (int i = 0;i < count;i += 4) {
        uint32_t a = 0,b;
        if (under != NULL) memcpy(&a,under + i,4);
        memcpy(&b,over + i,4);
        a = (a & ~_Mask(b)) | b;
        memcpy(to + i,&a,4);
    }
}

/**
 * @brief      A sprite's line, from row + 16, over the line at x.
 */
static void _Overlay(int x,int count) {
    for (int i = 0;i < count;i++) if (row[16 + i] != 0) line[MARGIN + x + i] = row[16 + i];
}

#else
//
//      16 pixels at a time. esp.ld.128.usar.ip loads the 16 bytes an address is in, and notes where in
//      them it is, and esp.src.q takes 16 bytes from there out of two of those. They only take
//      some registers for addresses, and the compiler has no name for those, so each is put in one
//      that will do (INREGISTER).
//
#define INREGISTER(name,where,value) register uint8_t *name __asm__(where) = (uint8_t *)(value)

static void KEEPINRAM(_Merge)(uint8_t *to,const uint8_t *under,const uint8_t *over,int count) {
    const uint8_t *end = to + count;                                                // (In 32s)
    INREGISTER(t,"a0",to);INREGISTER(b,"a2",over);
    if (under == NULL) {
        __asm__ __volatile__(
            "esp.vld.128.ip         q1,%[b],16      \n"
            "1:                                     \n"
            "esp.ld.128.usar.ip     q3,%[b],16      \n"
            "esp.src.q              q1,q1,q3        \n"
            "esp.vst.128.ip         q1,%[to],16     \n"
            "esp.ld.128.usar.ip     q1,%[b],16      \n"
            "esp.src.q              q3,q3,q1        \n"
            "esp.vst.128.ip         q3,%[to],16     \n"
            "bltu                   %[to],%[end],1b \n"
            : [to] "+r" (t),[b] "+r" (b) : [end] "r" (end) : "memory");
        return;
    }
    INREGISTER(a,"a1",under);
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

static void KEEPINRAM(_Overlay)(int x,int count) {
    uint8_t *to = line + ((MARGIN + x) & ~15);
    int blocks = (((MARGIN + x) & 15) + count + 15) >> 4;
    INREGISTER(t,"a0",to);INREGISTER(f,"a1",row + 16 - (x & 15));
    __asm__ __volatile__(
        "esp.zero.q         q7              \n"
        "esp.vld.128.ip     q0,%[from],16   \n"
        "1:                                 \n"
        "esp.ld.128.usar.ip q1,%[from],16   \n"
        "esp.src.q          q2,q0,q1        \n"
        "esp.vld.128.ip     q5,%[to],0      \n"
        "esp.vcmp.eq.u8     q4,q2,q7        \n"
        "esp.andq           q5,q5,q4        \n"
        "esp.orq            q5,q5,q2        \n"
        "esp.vst.128.ip     q5,%[to],16     \n"
        "esp.orq            q0,q1,q1        \n"
        "addi               %[n],%[n],-1    \n"
        "bnez               %[n],1b         \n"
        : [from] "+r" (f),[to] "+r" (t),[n] "+r" (blocks) : : "memory");
}

#endif

// *******************************************************************************************
//
//                                          Sprites
//
// *******************************************************************************************

/**
 * @brief      Sprite memory has been written.
 */
void KEEPINRAM(VERADrawSprite)(uint32_t address,uint8_t data) {
    attributes[address & 1023] = data;
    sprites_changed = true;
}

/**
 * @brief      Work out the sprites again, if any has changed.
 */
static void KEEPINRAM(_FindSprites)(void) {
    sprites_changed = false;sprites_on = 0;
    for (int i = 0;i < 128;i++) {
        const uint8_t *a = attributes + i * 8;
        SPRITE *s = &sprites[i];
        s->depth = (a[6] >> 2) & 3;
        if (s->depth == 0) continue;
        order[sprites_on++] = i;
        s->address = (a[0] << 5) | (uint32_t)(a[1] & 15) << 13;s->bytes = (a[1] & 0x80) != 0;
        s->width = 8 << ((a[7] >> 4) & 3);s->height = 8 << (a[7] >> 6);
        s->x = a[2] | (a[3] & 3) << 8;s->y = a[4] | (a[5] & 3) << 8;
        if (s->x >= 1024 - 64) s->x -= 1024;                                        // It goes round to the left.
        s->flipX = (a[6] & 1) != 0;s->flipY = (a[6] & 2) != 0;s->offset = a[7] << 4;
    }
}

/**
 * @brief      Draw a sprite's line.
 */
static void KEEPINRAM(_DrawSprite)(const SPRITE *s,int y) {
    if (s->x >= width || s->x + s->width <= 0) return;
    int inside = (y - s->y) & 1023;
    if (s->flipY) inside = s->height - 1 - inside;
    const int bytes = s->bytes ? s->width : s->width >> 1,words = s->width >> 2;
    const uint8_t *from = vera.ram + ((s->address + inside * bytes) & MASK);        // (Its lines don't cross the end.)
    uint32_t *to = (uint32_t *)(row + 16);
    if (s->bytes) {
        const uint32_t *f = (const uint32_t *)from;
        for (int i = 0;i < words;i++) {
            const uint32_t p = s->flipX ? _Reverse(f[words - 1 - i]) : f[i];
            to[i] = (s->offset == 0) ? p : _OffsetBytes(p,s->offset);
        }
    } else {
        const uint16_t *f = (const uint16_t *)from;
        for (int i = 0;i < words;i++) {
            const uint32_t v = s->flipX ? f[words - 1 - i] : f[i];
            uint32_t p = halves[v & 255] | (uint32_t)halves[v >> 8] << 16;
            if (s->flipX) p = _Reverse(p);
            to[i] = _Offset(p,s->offset);
        }
    }
    to[words] = to[words + 1] = to[words + 2] = to[words + 3] = 0;                  // (0s after it, whatever was there)
    _Overlay(s->x,s->width);
}

// *******************************************************************************************
//
//                                          A line
//
// *******************************************************************************************

/**
 * @brief      Start a frame.
 *
 * @param[in]  d         VERA's registers
 * @param[in]  newWidth  Pixels in a line, before they are scaled : a multiple of 32
 */
void VERADrawStart(const VERADISPLAY *d,int newWidth) {
    width = newWidth;
    for (int i = 0;i < 2;i++) {
        const VERALAYER *v = &d->layer[i];
        LAYER *l = &layers[i];
        l->depth = v->config & 3;l->bitmap = (v->config & 4) != 0;l->more = (v->config & 8) != 0;
        l->map = (uint32_t)v->mapBase << 9;l->tiles = (uint32_t)(v->tileBase & 0xFC) << 9;
        l->columnShift = 5 + ((v->config >> 4) & 3);
        l->columns = (1 << l->columnShift) - 1;l->rows = (32 << (v->config >> 6)) - 1;
        l->widthShift = 3 + (v->tileBase & 1);l->heightShift = 3 + ((v->tileBase >> 1) & 1);
        l->stride = (((v->tileBase & 1) ? 640 : 320) << l->depth) >> 3;
        l->draw = tileKinds[l->depth][v->tileBase & 1];
    }
}

/**
 * @brief      A layer's line.
 *
 * @return     Its first pixel
 */
static const uint8_t *KEEPINRAM(_Layer)(const VERADISPLAY *d,int n,int y) {
    LAYER *l = &layers[n];
    const VERALAYER *v = &d->layer[n];
    if (l->bitmap) return _Bitmap(l,layerLine[n],y,(v->hScroll >> 4) & 0xF0);
    l->draw(l,layerLine[n],v->hScroll,y + v->vScroll);
    return layerLine[n] + (v->hScroll & ((1 << l->widthShift) - 1));
}

/**
 * @brief      Draw a line.
 *
 * @param[in]  d     The registers now
 * @param[in]  y     Which, before scaling
 *
 * @return     Its pixels, until the next is drawn. There can be anything after them.
 */
const uint8_t *KEEPINRAM(VERADrawLine)(const VERADISPLAY *d,int y) {
    static uint8_t found[3][128];
    int count[3] = { 0,0,0 };
    if (d->video & VERA_SPRITES_ON) {                                               // Which are on it, that there is time for
        if (sprites_changed) _FindSprites();
        int clocks = SPRITE_CLOCKS;
        for (int i = 0;i < sprites_on;i++) {
            const SPRITE *s = &sprites[order[i]];
            if (((y - s->y) & 1023) >= s->height) continue;
            clocks -= 3 + s->width + (s->bytes ? s->width >> 1 : s->width >> 2);    // And 2 for each word fetched
            if (clocks < 0) break;                                                  // (VERA would draw some of this one.)
            const int z = s->depth - 1;
            found[z][count[z]++] = order[i];
        }
    }
    const uint8_t *under = NULL;                                                    // So far. NULL is nothing.
    uint8_t *own = line + MARGIN;
    #define SPRITES(z)                                                                                      \
        if (count[z] != 0) {                                                                                \
            if (under == NULL) memset(own,0,width);                                                         \
            else if (under != own) _Merge(own,NULL,under,width);                                            \
            under = own;                                                                                    \
            for (int i = count[z] - 1;i >= 0;i--) _DrawSprite(&sprites[found[z][i]],y);                      \
        }
    #define LAYERLINE(n)                                                                                    \
        if (d->video & (VERA_LAYER_0 << (n))) {                                                             \
            const uint8_t *over = _Layer(d,n,y);                                                            \
            if (under == NULL) under = over; else { _Merge(own,under,over,width);under = own; }             \
        }
    SPRITES(0)
    LAYERLINE(0)
    SPRITES(1)
    LAYERLINE(1)
    SPRITES(2)
    if (under == NULL) { memset(own,0,width);under = own; }
    return under;
}
