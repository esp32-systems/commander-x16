// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   The sanity check : is the board fast enough for an X16 ? Each part is timed,
//                  with the display on, as it shares the PSRAM. The results are logged once.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include "x16.h"
#include "cpuloops.h"
#include "drawing.h"
#include "noise.h"
#include "together.h"
#ifndef RUNTIME
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif

extern const uint8_t test6502[],test65C02[];

#ifdef SANITY816
#define DORMANN_TESTS   (1)                                                         // It hasn't got BBR, BBS, RMB and SMB.
#else
#define DORMANN_TESTS   (2)
#endif

/**
 * @brief      Run one of Klaus Dormann's tests (a 64K image, started at $0400), in bank 0 of the
 *             RAM and ROM, until it jumps to itself.
 *
 * @return     Where that was.
 */
static uint16_t RunDormann(const MAP *map,const uint8_t *image) {
    memcpy(lowRAM,image,0xA000);
    lowRAM[0] = lowRAM[1] = 0;
    memcpy(ramBank[0],image + 0xA000,0x2000);
    memcpy(romBank[0],image + 0xC000,0x4000);
    map->setBanks();
    map->reset();
    CPU.pc = 0x0400;
    while (CPU.totalCycles < 200000000) {                                           // (Not for ever.)
        map->execute(10000);
        uint16_t pc = CPU.pc;
        map->execute(1);
        if (CPU.pc == pc) break;                                                    // One instruction, and still there.
    }
    return CPU.pc;
}

/**
 * @brief      Klaus Dormann's tests, in the X16's memory map : does the CPU work, and how fast is it,
 *             flat out ?
 */
static void TestDormann(void) {
    static const struct { const char *name;const uint8_t *image;uint16_t success; } tests[] = {
        { "6502 functional",test6502,0x3469 },                                      // (Its "jmp *" when passed)
        { "65C02 extended",test65C02,0x24F1 },
    };
    for (int i = 0;i < DORMANN_TESTS;i++) {
        const MAP *map = &regionMap;
        uint64_t start = COMClockMicroseconds();
        uint16_t pc = RunDormann(map,tests[i].image);
        uint64_t us = COMClockMicroseconds() - start;
        LOG("CPU %-8s %-20s %s at $%04X : %u.%u MHz",map->name,tests[i].name,
                    pc == tests[i].success ? "passed" : "FAILED",pc,
                    (unsigned)(CPU.totalCycles / us),(unsigned)(CPU.totalCycles * 10 / us % 10));
    }
}

//
//      Run something on core 1, and wait for it. (On the PC, just run it.)
//
#ifdef RUNTIME
static void OnCore1(void (*function)(void)) { function(); }
#else
static volatile bool finished;

static void Core1Task(void *function) {
    ((void (*)(void))function)();
    finished = true;
    vTaskDelete(NULL);
}

static void OnCore1(void (*function)(void)) {
    finished = false;
    if (xTaskCreatePinnedToCore(Core1Task,"core1",8192,function,5,NULL,1) != pdPASS) ERROR("Core 1");
    while (!finished) COMWait(10);
}
#endif

/**
 * @brief      Run each test, then wait.
 */
int MAINPROGRAM(void) {
    LOG("Sanity check started");
    OnCore1(DSPInitialise);                                                         // (So its interrupts are there.)
    MCInitialise();
#ifndef SANITY816
    OnCore1(DRWInitialise);
    NSEInitialise();
    OnCore1(DRWTime);
    OnCore1(NSETime);
#endif
    TestDormann();
    CPUTimeLoops();
#ifndef SANITY816
    TogetherAll();
#endif
    LOG("Sanity check done");
#ifndef SANITY816
    TogetherShow();
#endif
    while (COMAppRunning()) COMWait(16);
    return 0;
}
