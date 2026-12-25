// *******************************************************************************************
//
//      Name :      machine.h
//      Purpose :   The sanity check's X16 : memory, banks, and enough of VERA to cost the time.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************

#pragma once
#include "x16.h"
//
//      tests/sanity816 is this program with the 65C816 instead, in emulation mode.
//
#ifdef SANITY816
#include "cpu65816.h"
#define CPU             c816
#define CPUSetIRQ       C816SetIRQ
#else
#include "cpu65c02.h"
#define CPU             c02
#define CPUSetIRQ       C02SetIRQ
#endif

#define RAM_BANKS       (64)                                                        // 512K
#define ROM_BANKS       (32)                                                        // 512K
#define VRAM_SIZE       (0x20000)
#define LINE_CYCLES     (256)
#define FRAME_LINES     (525)
#define VBLANK_LINE     (480)

typedef struct {
    uint32_t address[2];                                                            // The two ports : where they are, and
    int32_t step[2];                                                                // what is added each time.
    uint8_t high[2];                                                                // $9F22, as written
    uint8_t control,enable,status;                                                  // CTRL, IEN and ISR
    uint8_t changed[VRAM_SIZE >> 11];                                               // Set for each 2K written to
} VERASTATE;

extern VERASTATE vera;
extern uint8_t *lowRAM;                                                             // $0000-$9FFF
extern uint8_t *videoRAM;                                                           // 128K
extern uint8_t *ramBank[RAM_BANKS],*romBank[ROM_BANKS];                             // Where each one is

typedef struct {                                                                    // A way of doing the memory map
    const char *name;
    void (*reset)(void);
    int (*execute)(int cycles);
    void (*setBanks)(void);
} MAP;

extern const MAP regionMap;

void *MCAllocateInternal(size_t size);
void MCInitialise(void);
void MCVerticalBlank(void);
uint8_t MCReadIO(uint16_t a);
void MCWriteIO(uint16_t a,uint8_t d);
