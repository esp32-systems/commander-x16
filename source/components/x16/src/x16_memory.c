// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      x16_memory.c
//      Purpose :   The X16's memory map, and the 65C02 in it.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A table of eight 8K regions : each pointer is to where the region's $0000 would be, so the
//      whole address is added to it. Changing a bank is one or two pointers. See documents/limits.md
//      for what else was tried.
//

#include <string.h>
#include <stdlib.h>
#include "x16_local.h"
#include "vera_fx.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#define RAM_BANK_SIZE   (0x2000)
#define ROM_BANK_SIZE   (0x4000)

uint8_t *lowRAM;
static uint8_t *bankedRAM,*systemROM;                                               // 2MB, and 512K
static uint8_t *noRAM,*noROM,*nowhere;                                              // Reading, and writing, what isn't there
static uint8_t **ramRead,**ramWrite,**romRead,**romWrite;                           // Each bank. romWrite is NULL but for RAM
static int ramBanks = X16_RAM_BANKS;
static uintptr_t readRegion[8],writeRegion[8],fetchRegion[8];                       // 0 : look more closely

static void *_Allocate(size_t size,bool internal) {
    #ifdef RUNTIME
    void *p = malloc(size);
    #else
    void *p = heap_caps_malloc(size,MALLOC_CAP_8BIT | (internal ? MALLOC_CAP_INTERNAL : MALLOC_CAP_SPIRAM));
    #endif
    if (p != NULL) memset(p,0,size);
    return p;
}

/**
 * @brief      Allocate the memory.
 *
 * @return     false if there isn't enough.
 */
bool X16MemoryInitialise(void) {
    lowRAM = _Allocate(0xA000,true);
    uint8_t **tables = _Allocate(sizeof(uint8_t *) * 256 * 4,true);
    bankedRAM = _Allocate(X16_RAM_BANKS * RAM_BANK_SIZE,false);
    systemROM = _Allocate(X16_ROM_BANKS * ROM_BANK_SIZE,false);
    noRAM = _Allocate(RAM_BANK_SIZE,false);noROM = _Allocate(ROM_BANK_SIZE,false);nowhere = _Allocate(RAM_BANK_SIZE,false);
    if (!lowRAM || !tables || !bankedRAM || !systemROM || !noRAM || !noROM || !nowhere) return false;
    for (int i = 0;i < RAM_BANK_SIZE;i++) noRAM[i] = 0xA0 + (i >> 8);               // The top half of the address, which
    for (int i = 0;i < ROM_BANK_SIZE;i++) noROM[i] = 0xC0 + (i >> 8);               // is still on the bus.
    memset(systemROM,0xFF,X16_ROM_BANKS * ROM_BANK_SIZE);
    ramRead = tables;ramWrite = tables + 256;romRead = tables + 512;romWrite = tables + 768;
    for (int i = 0;i < 256;i++) romRead[i] = (i < X16_ROM_BANKS) ? systemROM + i * ROM_BANK_SIZE : noROM;
    X16SetMemory(ramBanks);
    return true;
}

/**
 * @brief      Put a ROM in, from bank 0.
 */
void X16LoadROM(const uint8_t *data,int size) {
    const int most = X16_ROM_BANKS * ROM_BANK_SIZE;
    if (size > most) size = most;
    memcpy(systemROM,data,size);memset(systemROM + size,0xFF,most - size);
    DOSReset();
}

/**
 * @brief      How much banked RAM there is.
 *
 * @param[in]  banks  64 is 512K, and 256 is 2MB
 */
void X16SetMemory(int banks) {
    ramBanks = (banks < 1) ? 1 : (banks > X16_RAM_BANKS) ? X16_RAM_BANKS : banks;
    for (int i = 0;i < 256;i++) {
        const bool there = i < ramBanks;
        ramRead[i] = there ? bankedRAM + i * RAM_BANK_SIZE : noRAM;
        ramWrite[i] = there ? ramRead[i] : nowhere;
    }
    X16SetBankPointers();
}

int X16GetMemory(void) { return ramBanks; }

static inline __attribute__((always_inline)) void _SetRAM(void) {
    const int bank = lowRAM[0];
    readRegion[5] = fetchRegion[5] = (uintptr_t)ramRead[bank] - 0xA000;
    writeRegion[5] = (uintptr_t)ramWrite[bank] - 0xA000;
}

static int romBank = 0;                                                             // (Not always what is in $01)

static inline __attribute__((always_inline)) void _SetROM(int bank) {
    romBank = bank;
    readRegion[6] = readRegion[7] = fetchRegion[6] = fetchRegion[7] = (uintptr_t)romRead[bank] - 0xC000;
    writeRegion[6] = writeRegion[7] = romWrite[bank] ? (uintptr_t)romWrite[bank] - 0xC000 : 0;
}

void X16SetBankPointers(void) {
    for (int i = 0;i < 5;i++) readRegion[i] = writeRegion[i] = fetchRegion[i] = (uintptr_t)lowRAM;
    readRegion[4] = writeRegion[4] = 0;                                             // I/O is in here.
    _SetRAM();_SetROM(lowRAM[1]);
}

/**
 * @brief      Both banks are 0 after a reset.
 *
 * @param[in]  clear  Clear all the RAM as well
 */
void X16MemoryReset(bool clear) {
    if (clear) { memset(lowRAM,0,0xA000);memset(bankedRAM,0,X16_RAM_BANKS * RAM_BANK_SIZE); }
    lowRAM[0] = lowRAM[1] = 0;
    X16SetBankPointers();
}

// *******************************************************************************************
//
//                                          The CPU
//
// *******************************************************************************************

#define NOW(left)       (x16.runEnd - (left))                                       // From the cycles left of a run

//
//      I/O. VERA's data ports are by far the most used, and hardly ever need to know the time, so they have
//      their own quick way : not for FX, nor for what is written above video RAM.
//
static uint8_t KEEPINRAM(_ReadIO)(uint32_t a,int left) {
    const uint32_t n = a - 0x9F23;
    if (__builtin_expect(n < 2 && vera.fxControl == 0,1)) {
        VERAPORT *p = &vera.port[n];
        const uint8_t data = p->data;
        const uint32_t next = (p->address + p->step) & (VERA_RAM_SIZE - 1);
        p->address = next;p->data = vera.ram[next];
        return data;
    }
    if (n == 1 && vera.affine) return (vera.affine == AFFINE_CACHE) ? VERAFXAffine() : VERAFXAffineOther();
    if (n < 2) return VERAFXRead(n);
    return X16ReadIO(a,NOW(left));
}

static void KEEPINRAM(_WriteIO)(uint32_t a,uint8_t d,int left) {
    const uint32_t n = a - 0x9F23;
    if (__builtin_expect(n < 2,1)) {
        VERAPORT *p = &vera.port[n];
        const uint32_t address = p->address;
        if (__builtin_expect(address < VERA_PSG,1)) {                               // (The rest are told the time.)
            if (__builtin_expect(vera.fxControl != 0,0)) { VERAFXWrite(n,d);return; }
            uint8_t *ram = vera.ram;
            const uint32_t next = (address + p->step) & (VERA_RAM_SIZE - 1);
            ram[address] = d;
            vera.changed = true;
            p->address = next;p->data = ram[next];
            return;
        }
    }
    X16WriteIO(a,d,NOW(left));
}

static inline __attribute__((always_inline)) uint8_t _Read(uint16_t a,int left) {
    const uintptr_t p = readRegion[a >> 13];
    if (__builtin_expect(p != 0,1)) return *(uint8_t *)(p + a);
    if ((a >> 8) == 0x9F) return _ReadIO(a,left);
    return lowRAM[a];                                                               // $8000-$9EFF
}

static inline __attribute__((always_inline)) void _Write(uint16_t a,uint8_t d,int left) {
    if (__builtin_expect(a < 2,0)) {
        lowRAM[a] = d;
        if (a == 0) _SetRAM(); else _SetROM(lowRAM[1]);
        return;
    }
    const uintptr_t p = writeRegion[a >> 13];
    if (__builtin_expect(p != 0,1)) *(uint8_t *)(p + a) = d;
    else if ((a >> 8) == 0x9F) _WriteIO(a,d,left);
    else if (a < 0x9F00) lowRAM[a] = d;                                             // $8000-$9EFF (else ROM)
}

static inline __attribute__((always_inline)) uint32_t _Fetch16(uint32_t a) {
    const uint8_t *p = (const uint8_t *)(fetchRegion[a >> 13] + a);
    if (__builtin_expect((a & 0x1FFF) != 0x1FFF,1)) return p[0] | (p[1] << 8);      // Both in the same region
    a = (a + 1) & 0xFFFF;
    return p[0] | (*(uint8_t *)(fetchRegion[a >> 13] + a) << 8);
}

#define C02_READ(a)             _Read(a,0)
#define C02_WRITE(a,d)          _Write(a,d,0)
#define C02_READ_AT(a,left)     _Read(a,left)
#define C02_WRITE_AT(a,d,left)  _Write(a,d,left)
#define C02_FETCH(a)            (*(uint8_t *)(fetchRegion[(a) >> 13] + (a)))
#define C02_FETCH16(a)          _Fetch16(a)
//
//      The board selects ROM bank 0 as the CPU reads a vector, and it stays selected. $01 doesn't
//      change, so what is there is the bank to go back to.
//
#define C02_VECTOR()            _SetROM(0)
#include "c02_execute.h"
//
//      The 65C816 : the X16 doesn't use the bank in its addresses. It is too big for internal RAM, so
//      runs from flash, through the cache.
//
#define C816_READ(a)            _Read(a,0)
#define C816_WRITE(a,d)         _Write(a,d,0)
#define C816_READ_AT(a,left)    _Read(a,left)
#define C816_WRITE_AT(a,d,left) _Write(a,d,left)
#define C816_FETCH(a)           (*(uint8_t *)(fetchRegion[((a) >> 13) & 7] + ((a) & 0xFFFF)))
#define C816_VECTOR()           _SetROM(0)
#pragma push_macro("KEEPINRAM")
#undef KEEPINRAM
#define KEEPINRAM(f)            f
#include "c816_execute.h"
#pragma pop_macro("KEEPINRAM")

// *******************************************************************************************
//
//                                  For the debugger and control.py
//
// *******************************************************************************************

uint8_t X16ReadMemory(uint16_t a) {
    const uintptr_t p = readRegion[a >> 13];
    if (p != 0) return *(uint8_t *)(p + a);
    if ((a >> 8) != 0x9F) return lowRAM[a];
    if (a == 0x9F23 || a == 0x9F24) return vera.port[a - 0x9F23].data;
    return (a >= 0x9F20 && a < 0x9F3E) ? VERARead(a & 31) : 0x9F;
}

void X16WriteMemory(uint16_t a,uint8_t d) { _Write(a,d,x16.runEnd - x16.clock); }

uint8_t X16BusRead(uint16_t a) { return _Read(a,x16.runEnd - x16.clock); }

/**
 * @brief      Put something in one of the cartridge's banks.
 */
void X16SetROMBank(int bank,uint8_t *memory,bool canWrite) {
    romRead[bank] = (memory != NULL) ? memory : noROM;
    romWrite[bank] = (memory != NULL && canWrite) ? memory : NULL;
    if (romBank == bank) _SetROM(bank);
}

uint8_t *X16GetROM(int bank) { return systemROM + bank * ROM_BANK_SIZE; }
int X16GetROMBank(void) { return romBank; }

uint8_t X16ReadBank(int bank,uint16_t offset) {
    return (bank < 256) ? ramRead[bank][offset & 0x1FFF] : romRead[bank & 255][offset & 0x3FFF];
}

void X16WriteBank(int bank,uint16_t offset,uint8_t data) {
    if (bank < 256) ramWrite[bank][offset & 0x1FFF] = data;
    else if (romRead[bank & 255] != noROM) romRead[bank & 255][offset & 0x3FFF] = data; // (The ROM is a copy, until a reset.)
}
