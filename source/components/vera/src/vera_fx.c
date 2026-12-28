// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      vera_fx.c
//      Purpose :   VERA FX : the ports when any of it is on, the cache, the multiplier and the helpers.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      From VERA's source : addr_data.v, vram_if.v and mult_accum.v.
//
//      The hardware does an access's steps in the clocks after it. The CPU is far too slow to see
//      between them, so they are all done here at once, in the same order.
//
//      Positions are 11 bits and 9 of fraction, and increments 6 and 9, or 11 and 4 "times 32".
//

#include "vera_module.h"
#include "vera_module_local.h"
#include "vera_fx.h"
#include <string.h>

FX veraFX;
#define fx veraFX

#define MASK                (VERA_RAM_SIZE - 1)
#define HALF                (256)

#define FX_TRANSPARENT      (0x80)                                                  // In $9F29, vera.fxControl
#define FX_CACHE_WRITE      (0x40)
#define FX_CACHE_FILL       (0x20)
#define FX_CYCLE            (0x10)
#define FX_HOP              (0x08)
#define FX_NIBBLES          (0x04)
#define FX_MODE             (0x03)

#define MODE_LINE           (1)
#define MODE_POLYGON        (2)
#define MODE_AFFINE         (3)

#define ON(bit)             ((vera.fxControl & (bit)) != 0)

#define NIBBLE              (0x02)                                                  // In $9F22 : the second half
#define NIBBLE_STEP         (0x04)

void VERAFXReset(void) {
    fx = (FX){ .x = HALF,.y = HALF,.mapAt = vera.ram,.mapBits = 1 };
    vera.affine = 0;
}

static inline bool _TwoBits(void) {                                                 // Polygons, at 2 bits a pixel
    return (vera.fxControl & (FX_MODE | FX_NIBBLES)) == (MODE_POLYGON | FX_NIBBLES) && (fx.tiles & 1);
}

// *******************************************************************************************
//
//                                  Addresses, and positions
//
// *******************************************************************************************

static inline void _Fetch(VERAPORT *p) { p->data = vera.ram[p->address]; }

/**
 * @brief      What a port's address has added to it, and its nibble changed if that's what steps.
 */
static int KEEPINRAM(_StepOf)(int n) {
    VERAPORT *p = &vera.port[n];
    if (p->step == 0) {
        if (!ON(FX_NIBBLES) || !(p->high & NIBBLE_STEP)) return 0;
        const bool second = (p->high & NIBBLE) != 0;
        p->high ^= NIBBLE;
        return (p->high & 8) ? (second ? 0 : -1) : (second ? 1 : 0);
    }
    if (n == 1 && ON(FX_HOP) && (p->step == 4 || p->step == 320)) {                 // 1, then the rest of it
        return ((p->address & 3) == fx.hopStart) ? 1 : p->step - 1;
    }
    return p->step;
}

static inline int32_t _Number(uint16_t step) {
    const int32_t n = (int32_t)((uint32_t)step << 17) >> 17;                        // 15 bits, signed
    return (step & 0x8000) ? (int32_t)((uint32_t)n << 5) : n;
}

static inline void _Move(void) { fx.x = (fx.x + fx.addX) & POSITION;fx.y = (fx.y + fx.addY) & POSITION; }

/**
 * @brief      ADDR1 from the position : a pixel of a tile in the map, or of a line.
 */
static void KEEPINRAM(_Find)(void) {
    VERAPORT *p = &vera.port[1];
    const int mode = vera.fxControl & FX_MODE;
    if (mode != MODE_AFFINE && mode != MODE_POLYGON) return;                        // (It is done when one of them is on.)
    fx.find = false;
    const bool nibbles = ON(FX_NIBBLES);
    int nibble = 0;
    if (mode == MODE_POLYGON) {
        const int x = (int32_t)(fx.x << 12) >> 21;                                  // (Can be less than 0)
        p->address = (vera.port[0].address + (nibbles ? x >> 1 : x)) & MASK;
        nibble = nibbles ? x & 1 : 0;
    } else {
        const int x = fx.x >> 9,y = fx.y >> 9;
        const int bits = fx.mapBits,mask = (1 << bits) - 1;
        const uint32_t entry = (fx.mapAt - vera.ram) + (((y >> 3) & mask) << bits) + ((x >> 3) & mask);
        const bool outside = ((x | y) >> (bits + 3)) != 0;
        const int tile = ((fx.tiles & 2) && outside) ? 0 : vera.ram[entry & MASK];
        const uint32_t pixel = (tile << 6) | ((y & 7) << 3) | (x & 7);
        p->address = (fx.tilesAt + (nibbles ? pixel >> 1 : pixel)) & MASK;
        nibble = nibbles ? x & 1 : 0;
    }
    p->high = (p->high & ~NIBBLE) | (nibble ? NIBBLE : 0);
    _Fetch(p);
    if (mode == MODE_AFFINE && !vera.affine) VERAFXPrepare();                       // (It can be, now that has gone.)
}

/**
 * @brief      Port 0 has been used, or port 1 : what happens to the addresses.
 */
static void KEEPINRAM(_Used)(int n,bool write) {
    VERAPORT *p = &vera.port[n];
    const int mode = vera.fxControl & FX_MODE;
    if (n == 0) {
        p->address = (p->address + _StepOf(0)) & MASK;
        _Fetch(p);
        if (mode == MODE_POLYGON && !write) _Move();
        return;
    }
    switch (mode) {
        case 0:
            p->address = (p->address + _StepOf(1)) & MASK;
            break;
        case MODE_LINE:                                                             // Along, and across too if it's over
            _Move();
            p->address = (p->address + _StepOf(1)) & MASK;
            if (fx.x & 0x200) {
                const uint8_t high = vera.port[0].high;
                p->address = (p->address + _StepOf(0)) & MASK;
                vera.port[0].high = high;
                fx.x &= ~0x200;
            }
            break;
        case MODE_POLYGON:
            if (fx.poke) return;
            if (!write) { _Move();_Find();return; }
            p->address = (p->address + _StepOf(1)) & MASK;
            break;
        case MODE_AFFINE:
            _Move();_Find();
            return;
    }
    _Fetch(p);
}

/**
 * @brief      ADDR1's low byte is written.
 *
 * @return     What it becomes
 */
uint8_t KEEPINRAM(VERAFXSetLow)(uint8_t old,uint8_t data) {
    if (ON(FX_HOP)) fx.hopStart = data & 3;
    if (!_TwoBits()) return data;
    fx.poke = true;
    return (old & 0xFC) | (data & 3);
}

// *******************************************************************************************
//
//                                  The cache, and the multiplier
//
// *******************************************************************************************

static inline uint32_t _Cache(void) {
    uint32_t v;
    memcpy(&v,fx.cache,4);                                                          // (Both the P4 and the PC have the low byte first.)
    return v;
}

/**
 * @brief      The cache, or if it's on what the multiplier makes of it.
 */
static uint32_t KEEPINRAM(_Result)(void) {
    const uint32_t cache = _Cache();
    if (!(fx.multiply & 0x10)) return cache;
    const uint32_t product = (int32_t)(int16_t)cache * (int16_t)(cache >> 16);
    return (fx.multiply & 0x20) ? fx.total - product : fx.total + product;
}

/**
 * @brief      The next place in the cache, after a byte.
 */
static inline void _NextByte(void) {
    if (fx.multiply & 1) fx.index ^= 2; else fx.index = (fx.index + 2) & 7;
}

// *******************************************************************************************
//
//                                          The ports
//
// *******************************************************************************************

/**
 * @brief      Something has been written : can VERAFXAffine() be used, and what does it need?
 */
void KEEPINRAM(VERAFXPrepare)(void) {
    const int how = vera.fxControl & (FX_MODE | FX_NIBBLES | FX_CACHE_FILL);
    vera.affine = 0;
    if (how == (MODE_AFFINE | FX_NIBBLES | FX_CACHE_FILL)) {                        // (All the tiles have to be there.)
        if (fx.tilesAt + 256 * 32 <= VERA_RAM_SIZE) vera.affine = AFFINE_NIBBLES;
    } else if (!(vera.port[1].high & NIBBLE) && fx.tilesAt + 256 * 64 <= VERA_RAM_SIZE) {
        if (how == (MODE_AFFINE | FX_CACHE_FILL) && !(fx.multiply & 1)) vera.affine = AFFINE_CACHE;
        if (how == MODE_AFFINE) vera.affine = AFFINE_PLAIN;
    }
    fx.tilesFrom = vera.ram + fx.tilesAt;
    fx.columnMask = (1 << fx.mapBits) - 1;
    fx.rowMask = fx.columnMask << fx.mapBits;fx.rowShift = 12 - fx.mapBits;
    fx.outside = (fx.tiles & 2) ? POSITION & ~((1 << (fx.mapBits + 12)) - 1) : 0;
}

/**
 * @brief      The same as VERAFXAffine(), for the other two kinds.
 */
uint8_t KEEPINRAM(VERAFXAffineOther)(void) {
    FX *f = &veraFX;
    VERAPORT *p = &vera.port[1];
    const uint8_t data = p->data;
    const uint32_t x = (f->x + f->addX) & POSITION,y = (f->y + f->addY) & POSITION;
    f->x = x;f->y = y;
    uint32_t pixel = ((y >> 6) & 0x38) | ((x >> 9) & 7);
    if (((x | y) & f->outside) == 0) {
        pixel |= f->mapAt[((y >> f->rowShift) & f->rowMask) + ((x >> 12) & f->columnMask)] << 6;
    }
    if (vera.affine == AFFINE_NIBBLES) {
        const uint32_t index = f->index,high = p->high;
        const uint8_t half = (high & NIBBLE) ? data & 15 : data >> 4;
        uint8_t *to = &f->cache[index >> 1];
        *to = (index & 1) ? (*to & 0xF0) | half : (*to & 0x0F) | (half << 4);
        f->index = (index + 1) & 7;
        p->high = (high & ~NIBBLE) | ((pixel & 1) * NIBBLE);
        pixel >>= 1;
    }
    p->address = f->tilesAt + pixel;p->data = f->tilesFrom[pixel];
    return data;
}

/**
 * @brief      Read DATA0 or DATA1, with some of FX on.
 */
uint8_t KEEPINRAM(VERAFXRead)(int n) {
    const VERAPORT *p = &vera.port[n];
    const uint8_t data = p->data;
    if (ON(FX_CACHE_FILL)) {
        uint8_t *to = &fx.cache[fx.index >> 1];
        if (ON(FX_NIBBLES)) {
            const uint8_t half = (p->high & NIBBLE) ? data & 15 : data >> 4;
            *to = (fx.index & 1) ? (*to & 0xF0) | half : (*to & 0x0F) | (half << 4);
            fx.index = (fx.index + 1) & 7;
        } else {
            *to = data;
            _NextByte();
        }
    } else if (n == 0 && (vera.fxControl & (FX_MODE | FX_CYCLE)) == (MODE_POLYGON | FX_CYCLE)) _NextByte();
    _Used(n,false);
    return data;
}

/**
 * @brief      Write only some bits of the 4 bytes an address is in.
 */
static inline void _WriteFour(uint32_t address,uint32_t data,uint32_t mask) {
    uint32_t *to = (uint32_t *)(vera.ram + (address & ~3));
    *to = (*to & ~mask) | (data & mask);
}

/**
 * @brief      Bits to nibbles : bit 0 is the first byte's low one.
 */
static inline uint32_t _Nibbles(uint32_t bits) {
    bits = (bits | (bits << 12)) & 0x000F000F;
    bits = (bits | (bits << 6)) & 0x03030303;
    bits = (bits | (bits << 3)) & 0x11111111;
    return (bits << 4) - bits;
}

/**
 * @brief      Which nibbles, or bytes, aren't 0.
 */
static inline uint32_t _Solid(uint32_t data,bool nibbles) {
    data |= data >> 1;data |= data >> 2;data &= 0x11111111;                         // Bit 0 of each nibble
    if (!nibbles) { data = (data | (data >> 4)) & 0x01010101;return (data << 8) - data; }
    return (data << 4) - data;
}

/**
 * @brief      Is all of the cache to be written at once, with nothing left out ?
 */
static inline __attribute__((always_inline)) bool _IsWhole(int n,uint8_t data,const VERAPORT *p) {
    return n == 0 && data == 0 && p->step != 0 && p->address < VERA_PSG &&
           (vera.fxControl & (FX_CACHE_WRITE | FX_TRANSPARENT | FX_CYCLE | FX_NIBBLES)) == FX_CACHE_WRITE;
}

static inline __attribute__((always_inline)) void _WriteWhole(VERAPORT *p,uint32_t four) {
    uint8_t *ram = vera.ram;
    const uint32_t at = p->address,next = (at + p->step) & MASK;
    *(uint32_t *)(ram + (at & ~3)) = four;
    vera.changed = true;
    p->address = next;p->data = ram[next];
}

/**
 * @brief      Write DATA0 or DATA1, with some of FX on.
 */
static void __attribute__((noinline)) KEEPINRAM(_Write)(int n,uint8_t data) {
    VERAPORT *p = &vera.port[n];
    const uint32_t at = p->address;
    const uint8_t cached = fx.cache[fx.index >> 1];
    if (_IsWhole(n,data,p)) { _WriteWhole(p,_Result());return; }                    // (With the multiplier)
    if (n == 1 && fx.poke && (vera.fxControl & FX_MODE) == MODE_POLYGON) {          // Just 2 bits, of what was fetched
        const uint8_t mask = 0xC0 >> ((data >> 6) * 2);
        VERAStore(at,(p->data & ~mask) | (cached & mask));
        fx.poke = false;
        return;                                                                     // (The address stays as it was.)
    }
    if (at >= VERA_PSG) VERAStore(at,data);                                         // These never have any of it.
    else {
        vera.changed = true;
        const bool nibbles = ON(FX_NIBBLES),through = ON(FX_TRANSPARENT);
        const uint8_t byte = ON(FX_CYCLE) ? cached : data;
        if (ON(FX_CACHE_WRITE)) {
            const uint32_t four = ON(FX_CYCLE) ? byte * 0x01010101u : _Result();
            _WriteFour(at,four,through ? _Solid(four,nibbles) : (data == 0) ? 0xFFFFFFFF : ~_Nibbles(data));
        } else if (nibbles) {
            const uint8_t mask = (p->high & NIBBLE) ? 0x0F : 0xF0;
            if (!through || (byte & mask) != 0) vera.ram[at] = (vera.ram[at] & ~mask) | (byte & mask);
        } else if (!through || byte != 0) vera.ram[at] = byte;
    }
    _Used(n,true);
}

/**
 * @brief      The same, but all of the cache at once goes the quickest way : clearing, copying, and turned pictures. It is
 *             separate so that no registers have to be saved for it.
 */
void KEEPINRAM(VERAFXWrite)(int n,uint8_t data) {
    VERAPORT *p = &vera.port[n];
    if (!(fx.multiply & 0x10) && _IsWhole(n,data,p)) { _WriteWhole(p,_Cache());return; }
    _Write(n,data);
}

// *******************************************************************************************
//
//                              Its registers : $9F29 to $9F2C
//
// *******************************************************************************************

static void _Accumulate(void) { fx.total = _Result(); }

/**
 * @brief      Write one.
 *
 * @param[in]  select  DCSEL, 2 or more
 * @param[in]  reg     0-3
 */
void KEEPINRAM(VERAFXSetRegister)(int select,int reg,uint8_t data) {
    const int mode = vera.fxControl & FX_MODE;
    const bool halves = mode == MODE_LINE || mode == MODE_POLYGON;
    switch (select * 4 + reg) {
        case 2*4+0: vera.fxControl = data;break;
        case 2*4+1: fx.tiles = data;fx.tilesAt = (uint32_t)(data >> 2) << 11;break;
        case 2*4+2:
            fx.map = data;fx.mapAt = vera.ram + ((uint32_t)(data >> 2) << 11);
            fx.mapBits = (data & 3) * 2 + 1;                                        // 2, 8, 32 or 128 tiles
            break;
        case 2*4+3:
            fx.multiply = data & 0x31;
            fx.index = (data >> 1) & 7;
            if (data & 0x80) fx.total = 0; else if (data & 0x40) _Accumulate();
            break;
        case 3*4+0: fx.stepX = (fx.stepX & 0xFF00) | data;fx.addX = _Number(fx.stepX);break;
        case 3*4+1:
            fx.stepX = (fx.stepX & 0xFF) | (data << 8);fx.addX = _Number(fx.stepX);
            if (mode == MODE_LINE) fx.x &= ~0x200;
            if (halves) fx.x = (fx.x & ~0x1FF) | HALF;
            break;
        case 3*4+2: fx.stepY = (fx.stepY & 0xFF00) | data;fx.addY = _Number(fx.stepY);break;
        case 3*4+3:
            fx.stepY = (fx.stepY & 0xFF) | (data << 8);fx.addY = _Number(fx.stepY);
            if (halves) fx.y = (fx.y & ~0x1FF) | HALF;
            break;
        case 4*4+0: fx.x = (fx.x & ~0x1FE00) | (data << 9);fx.find = true;break;
        case 4*4+1: fx.x = (fx.x & 0x1FFFE) | ((uint32_t)(data & 7) << 17) | (data >> 7);fx.find = true;break;
        case 4*4+2: fx.y = (fx.y & ~0x1FE00) | (data << 9);fx.find = true;break;
        case 4*4+3: fx.y = (fx.y & 0x1FFFE) | ((uint32_t)(data & 7) << 17) | (data >> 7);fx.find = true;break;
        case 5*4+0: fx.x = (fx.x & ~0x1FE) | (data << 1);break;
        case 5*4+1: fx.y = (fx.y & ~0x1FE) | (data << 1);break;
        case 6*4+0:  case 6*4+1:  case 6*4+2:  case 6*4+3:
            fx.cache[reg] = data;break;
    }
    if (fx.find) _Find();
    if (select == 2) VERAFXPrepare();
}

/**
 * @brief      How long a polygon's line is, and where it starts.
 *
 * @param[in]  reg   2 or 3 : the low or high part
 */
static uint8_t KEEPINRAM(_Length)(int reg) {
    const int length = ((fx.y >> 9) - (fx.x >> 9)) & 0x3FF;
    if (reg == 3) return (length >> 3) << 1;
    const bool nibbles = ON(FX_NIBBLES),two = _TwoBits(),wrong = (length >> 8) == 3; // Wrong : it is less than 0.
    uint8_t v = wrong ? 0 : (length & 7) << 1;
    if (!wrong) {
        v |= nibbles ? ((fx.x >> 11) & 1) << 4 : ((length >> 3) & 1) << 4;
        v |= ((fx.x >> 9) & 3) << 5;
    }
    if (two) v |= ((fx.x >> 8) & 1) | ((fx.y >> 8) & 1) << 7;
    else if (length >= (nibbles ? 8 : 16)) v |= 0x80;
    return v;
}

/**
 * @brief      Read one of those that aren't just the version : and what doing that does.
 *
 * @return     -1 if it is
 */
int KEEPINRAM(VERAFXGetRegister)(int select,int reg) {
    if (select == 2 && reg == 0) return vera.fxControl;
    if (select == 5 && reg >= 2) return _Length(reg);
    if (select == 6 && reg == 0) fx.total = 0;
    if (select == 6 && reg == 1) _Accumulate();
    return -1;
}
