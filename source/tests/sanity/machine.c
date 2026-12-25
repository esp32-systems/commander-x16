// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      machine.c
//      Purpose :   The sanity check's X16 : its memory, and VERA's ports and interrupt.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdlib.h>
#include "machine.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

VERASTATE vera;
uint8_t *lowRAM,*videoRAM;
uint8_t *ramBank[RAM_BANKS],*romBank[ROM_BANKS];
static volatile uint8_t special;                                                    // (Stands in for the palette etc.)

//
//      What a port's address steps by, from the top 4 bits of $9F22.
//
static const int16_t steps[16] = { 0,1,2,4,8,16,32,64,128,256,512,40,80,160,320,640 };

/**
 * @brief      Memory in the chip, not in the PSRAM.
 */
void *MCAllocateInternal(size_t size) {
#ifdef RUNTIME
    void *p = calloc(1,size);
#else
    void *p = heap_caps_calloc(1,size,MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
#endif
    if (p == NULL) ERROR("Internal memory");
    return p;
}

/**
 * @brief      Allocate it all : the banks are in PSRAM (calloc() of this much), the rest isn't.
 */
void MCInitialise(void) {
    lowRAM = MCAllocateInternal(0xA000);
    videoRAM = MCAllocateInternal(VRAM_SIZE);
    uint8_t *ram = calloc(RAM_BANKS,0x2000),*rom = calloc(ROM_BANKS,0x4000);
    if (ram == NULL || rom == NULL) ERROR("Banks");
    for (int i = 0;i < RAM_BANKS;i++) ramBank[i] = ram + i * 0x2000;
    for (int i = 0;i < ROM_BANKS;i++) romBank[i] = rom + i * 0x4000;
}

/**
 * @brief      The end of the picture : interrupt, if that is enabled.
 */
void MCVerticalBlank(void) {
    vera.status |= 1;
    if (vera.enable & 1) CPUSetIRQ(true);
}

static inline __attribute__((always_inline)) uint32_t _Step(int port) {             // The address, then move it on.
    uint32_t a = vera.address[port];
    vera.address[port] = (a + vera.step[port]) & (VRAM_SIZE - 1);
    return a;
}

static inline __attribute__((always_inline)) void _WriteData(int port,uint8_t d) {
    uint32_t a = _Step(port);
    videoRAM[a] = d;
    vera.changed[a >> 11] = 1;
    if (__builtin_expect(a >= 0x1F9C0,0)) special = d;                              // PSG, palette, sprites
}

/**
 * @brief      Read $9F00-$9FFF. Only VERA is here.
 */
uint8_t KEEPINRAM(MCReadIO(uint16_t a)) {
    int port = vera.control & 1;
    switch (a) {
        case 0x9F20:    return vera.address[port];
        case 0x9F21:    return vera.address[port] >> 8;
        case 0x9F22:    return (vera.high[port] & 0xFE) | (vera.address[port] >> 16);
        case 0x9F23:    return videoRAM[_Step(0)];
        case 0x9F24:    return videoRAM[_Step(1)];
        case 0x9F25:    return vera.control;
        case 0x9F26:    return vera.enable;
        case 0x9F27:    return vera.status;
    }
    return 0;
}

/**
 * @brief      Write $9F00-$9FFF.
 */
void KEEPINRAM(MCWriteIO(uint16_t a,uint8_t d)) {
    int port = vera.control & 1;
    switch (a) {
        case 0x9F20:    vera.address[port] = (vera.address[port] & 0x1FF00) | d;break;
        case 0x9F21:    vera.address[port] = (vera.address[port] & 0x100FF) | (d << 8);break;
        case 0x9F22:
            vera.address[port] = (vera.address[port] & 0xFFFF) | ((d & 1) << 16);
            vera.high[port] = d;
            vera.step[port] = (d & 8) ? -steps[d >> 4] : steps[d >> 4];             // Bit 3 : backwards
            break;
        case 0x9F23:    _WriteData(0,d);break;
        case 0x9F24:    _WriteData(1,d);break;
        case 0x9F25:    vera.control = d & 0x7F;break;
        case 0x9F26:    vera.enable = d;break;
        case 0x9F27:                                                                // Writing 1s clears them.
            vera.status &= ~(d & 7);
            if ((vera.status & vera.enable & 7) == 0) CPUSetIRQ(false);
            break;
    }
}
