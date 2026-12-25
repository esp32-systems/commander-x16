// *******************************************************************************************
//
//      Name :      map_region.c
//      Purpose :   The X16's memory map by tables of eight 8K regions.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
//
//      Tables of 256 byte pages were tried too : changing a bank often took 73% of a core that way,
//      not 60%, and nothing was much quicker.
//
//      Each pointer is to where the region's $0000 would be, so the whole address is added to
//      it. Changing a bank is one or two pointers. But I/O is only a page of $8000-$9FFF, so
//      that region is always looked at more closely.
//
#define C02Reset    RegionReset
#define C02Execute  RegionExecute
#define C816Reset   RegionReset
#define C816Execute RegionExecute

#include "machine.h"

static uintptr_t readRegion[8],writeRegion[8],fetchRegion[8];                       // 0 : see _Read() and _Write()

static inline __attribute__((always_inline)) void _SetRAM(void) {
    readRegion[5] = writeRegion[5] = fetchRegion[5] = (uintptr_t)ramBank[lowRAM[0] % RAM_BANKS] - 0xA000;
}

static inline __attribute__((always_inline)) void _SetROM(void) {
    uintptr_t p = (uintptr_t)romBank[lowRAM[1] % ROM_BANKS] - 0xC000;
    readRegion[6] = readRegion[7] = fetchRegion[6] = fetchRegion[7] = p;
}

static void _SetBanks(void) {
    for (int i = 0;i < 5;i++) readRegion[i] = writeRegion[i] = fetchRegion[i] = (uintptr_t)lowRAM;
    readRegion[4] = writeRegion[4] = 0;                                             // I/O is in here.
    writeRegion[6] = writeRegion[7] = 0;                                            // ROM
    _SetRAM();_SetROM();
}

static inline __attribute__((always_inline)) uint8_t _Read(uint16_t a) {
    uintptr_t p = readRegion[a >> 13];
    if (__builtin_expect(p != 0,1)) return *(uint8_t *)(p + a);
    if ((a >> 8) == 0x9F) return MCReadIO(a);
    return lowRAM[a];                                                               // $8000-$9EFF
}

static inline __attribute__((always_inline)) void _Write(uint16_t a,uint8_t d) {
    if (__builtin_expect(a < 2,0)) {
        lowRAM[a] = d;
        if (a == 0) _SetRAM(); else _SetROM();
        return;
    }
    uintptr_t p = writeRegion[a >> 13];
    if (__builtin_expect(p != 0,1)) *(uint8_t *)(p + a) = d;
    else if ((a >> 8) == 0x9F) MCWriteIO(a,d);
    else if (a < 0x9F00) lowRAM[a] = d;                                             // $8000-$9EFF (else ROM)
}

#ifdef SANITY816                                                                    // Only the first 64K is anything.
#define C816_READ(a)        (((a) >> 16) ? 0 : _Read(a))
#define C816_FETCH(a)       (*(uint8_t *)(fetchRegion[((a) >> 13) & 7] + ((a) & 0xFFFF)))
#define C816_WRITE(a,d)     { if (((a) >> 16) == 0) _Write(a,d); }
#undef KEEPINRAM                                                                    // Too big : it runs from flash,
#define KEEPINRAM(f) f                                                              // through the cache.
#include "c816_execute.h"
#else
#define C02_READ(a)         _Read(a)
#define C02_FETCH(a)        (*(uint8_t *)(fetchRegion[(a) >> 13] + (a)))
#define C02_WRITE(a,d)      _Write(a,d)
#include "c02_execute.h"
#endif

const MAP regionMap = { "regions",RegionReset,RegionExecute,_SetBanks };
