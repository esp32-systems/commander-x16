// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpuloops.c
//      Purpose :   Runs the programs in loops.asm, times them, and checks what they did.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include "machine.h"
#include "cpuloops.h"

extern const uint8_t loops[];                                                       // loops.asm
extern const uint32_t loops_size;

#define PASSES()        (lowRAM[0x10] | (lowRAM[0x11] << 8))
#define FRAMES()        (lowRAM[0x14] | (lowRAM[0x15] << 8))

/**
 * @brief      Is video RAM filled up to the port's address by this pass, and by the last one
 *             after it ? expected gives what a pass puts at an address.
 */
static bool _CheckVideo(uint32_t base,uint32_t size,uint32_t at,uint8_t (*expected)(int pass,uint32_t a)) {
    int pass = PASSES();
    if (pass == 0) return false;
    for (uint32_t i = 0;i < size;i++) {
        if (videoRAM[base + i] != expected(i < at ? pass : pass - 1,i)) return false;
    }
    return true;
}

static uint8_t _CopyByte(int pass,uint32_t a) { return ramBank[((pass & 7) << 3) + (a >> 13)][a & 0x1FFF]; }
static uint8_t _FillByte(int pass,uint32_t a) { return pass; }
static uint8_t _VideoByte(int pass,uint32_t a) { return videoRAM[a]; }

static bool _CheckOrdinary(void) {
    bool ok = PASSES() > 0;
    for (int i = 0;i < 0x400;i++) ok &= lowRAM[0x5000 + i] == (uint8_t)(lowRAM[0x4000 + i] + 0x55);
    for (int i = 0;i < 64;i++) ok &= lowRAM[0x5400 + i] == (uint8_t)(i * i);
    return ok;
}
static bool _CheckBanks(void) {
    bool ok = PASSES() > 0;
    for (int b = 1;b < 32;b++) {
        for (int i = 0;i < 4;i++) ok &= ramBank[b][0xA0 + i] == (uint8_t)~romBank[b][0x40 + i];
    }
    return ok;
}
static bool _CheckCopy(void) { return _CheckVideo(0,0x10000,vera.address[0],_CopyByte); }
static bool _CheckFill(void) { return _CheckVideo(0,0x1F000,vera.address[0],_FillByte); }
static bool _CheckCopyVideo(void) { return _CheckVideo(0x10000,0x8000,0x8000,_VideoByte); }
static bool _CheckLong(void) {                                                      // The sum, after that many passes
    uint8_t sum = 0;
    for (int i = 0;i < 800;i++) sum += lowRAM[0x4000 + (i & 0xFF)];
    return PASSES() > 0 && lowRAM[0x5501] == (uint8_t)(sum * PASSES());
}

static const struct { const char *name;bool (*check)(void); } programs[CPU_PROGRAMS] = {
    { "fixed RAM",_CheckOrdinary },
    { "changing banks",_CheckBanks },
    { "banked RAM to VERA",_CheckCopy },
    { "filling video RAM",_CheckFill },
    { "copying video RAM",_CheckCopyVideo },
    { "16K of ROM code",_CheckLong },
    { "256K of ROM code",_CheckLong },
};

/**
 * @brief      Set memory up, with the programs and some data in it, and start one.
 */
void CPUStart(const MAP *map,int program) {
    uint32_t seed = 1;
    if (loops_size != 0x1000 + 0x100 + 0x4000) ERROR("loops.asm");
    memset(lowRAM,0,0xA000);
    memset(videoRAM,0,VRAM_SIZE);
    memset(&vera,0,sizeof(vera));
    memcpy(lowRAM + 0x1000,loops,0x1000);
    for (int i = 0;i < 0x400;i++) lowRAM[0x4000 + i] = (seed = seed * 1103515245 + 12345) >> 16;
    for (int b = 0;b < RAM_BANKS;b++) {
        memcpy(ramBank[b],loops + 0x1000,0x100);
        for (int i = 0x100;i < 0x2000;i++) ramBank[b][i] = (seed = seed * 1103515245 + 12345) >> 16;
    }
    for (int b = 0;b < ROM_BANKS;b++) {
        memcpy(romBank[b],loops + 0x1100,0x4000);
        for (int i = 0;i < 4;i++) romBank[b][0x40 + i] = b * 4 + i;
    }
    if (program == 4) {                                                             // Something to copy
        for (int i = 0;i < 0x8000;i++) videoRAM[i] = (seed = seed * 1103515245 + 12345) >> 16;
    }
    map->setBanks();
    map->reset();
    CPU.p &= ~0x04;
    CPU.pc = 0x1000 + program * 3;
}

/**
 * @brief      Run a frame, a line at a time.
 *
 * @param      over   Cycles run too many (kept from one to the next)
 */
void KEEPINRAM(CPURunFrame(const MAP *map,int *over)) {
    for (int line = 0;line < FRAME_LINES;line++) {
        if (line == VBLANK_LINE) MCVerticalBlank();
        int cycles = LINE_CYCLES - *over;
        *over = map->execute(cycles) - cycles;
    }
}

const char *CPUName(int program) { return programs[program].name; }
bool CPUCheck(int program) { return programs[program].check(); }

/**
 * @brief      Time them all : flat out, then a line at a time with interrupts.
 */
void CPUTimeLoops(void) {
    for (int p = 0;p < CPU_PROGRAMS;p++) {
        uint32_t speed[2];
        bool ok = true;
        for (int lines = 0;lines < 2;lines++) {
            CPUStart(&regionMap,p);
            uint64_t start = COMClockMicroseconds();
            if (lines) {
                int over = 0;
                vera.enable = 1;
                for (int i = 0;i < 60;i++) CPURunFrame(&regionMap,&over);
            } else {
                while (CPU.totalCycles < 8000000) regionMap.execute(100000);
            }
            uint64_t us = COMClockMicroseconds() - start;
            speed[lines] = CPU.totalCycles * 100 / us;
            ok &= CPUCheck(p) && FRAMES() == (lines ? 60 : 0);
        }
        LOG("CPU %-20s %s : %2u.%02u MHz, by lines %2u.%02u, so %u%% of a core",programs[p].name,ok ? "ok" : "FAILED",
                    (unsigned)speed[0] / 100,(unsigned)speed[0] % 100,(unsigned)speed[1] / 100,(unsigned)speed[1] % 100,
                    (unsigned)(80000 / speed[1]));
    }
}
