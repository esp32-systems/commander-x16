// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      vera_fx.h
//      Purpose :   VERA FX's state, and the quickest way to read a turned picture.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include "vera_module.h"

typedef struct {
    uint8_t tiles,map;                                                              // $9F2A and $9F2B, as written
    uint8_t multiply;                                                               // $9F2C : bits 5 and 4, and 0
    uint8_t cache[4] __attribute__((aligned(4)));
    uint8_t index;                                                                  // In the cache, in nibbles
    uint32_t total;                                                                 // The accumulator
    uint32_t x,y;                                                                   // 20 bits
    uint16_t stepX,stepY;                                                           // As written, with "times 32" at the top
    int32_t addX,addY;                                                              // The same, as numbers
    const uint8_t *mapAt;                                                           // Worked out from $9F2A and $9F2B : the map,
    const uint8_t *tilesFrom;                                                       // The tiles, in vera.ram
    uint32_t tilesAt;                                                               // the tiles, and the bits of a tile's number
    int mapBits;                                                                    // across it
    uint8_t hopStart;
    bool poke;                                                                      // The next write to DATA1 is 2 bits
    bool find;                                                                      // ADDR1 is to be found from the position
    //
    //      For VERAFXAffine() : where a row of the map is in y (its bits, once moved down by rowShift), those of
    //      x, and the bits that are outside the map, or 0 if it repeats.
    //
    uint32_t rowMask,columnMask,outside;
    int rowShift;
} FX;

extern FX veraFX;

#define POSITION            (0xFFFFF)                                               // 20 bits

#define AFFINE_CACHE        (1)                                                     // vera.affine : 8 bits, into the cache
#define AFFINE_NIBBLES      (2)                                                     // 4 bits, into the cache
#define AFFINE_PLAIN        (3)                                                     // 8 bits, only read

uint8_t VERAFXAffineOther(void);

/**
 * @brief      Read DATA1, if vera.affine is AFFINE_CACHE : a pixel of a turned picture, at 8 bits, that goes in the cache. It is by
 *             far the most used, a quarter of a million times a second or more. It does what VERAFXRead() does.
 */
static inline __attribute__((always_inline)) uint8_t VERAFXAffine(void) {
    FX *f = &veraFX;
    const uint32_t index = f->index;
    const uint8_t data = vera.port[1].data;
    const uint32_t x = (f->x + f->addX) & POSITION,y = (f->y + f->addY) & POSITION;
    f->x = x;f->y = y;
    f->cache[index >> 1] = data;
    f->index = (index + 2) & 7;
    uint32_t pixel = ((y >> 6) & 0x38) | ((x >> 9) & 7);
    if (__builtin_expect(((x | y) & f->outside) == 0,1)) {
        pixel |= f->mapAt[((y >> f->rowShift) & f->rowMask) + ((x >> 12) & f->columnMask)] << 6;
    }
    vera.port[1].address = f->tilesAt + pixel;vera.port[1].data = f->tilesFrom[pixel];
    return data;
}
