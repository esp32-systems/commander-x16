// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      x16_machine.c
//      Purpose :   The X16 : starting it, and running a frame.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A frame is 525 lines of 256 cycles. The CPU is run up to the end of each, less what it went
//      over by last time. A run is shorter if a VIA's timer is due to interrupt before then.
//

#include "x16_local.h"
#include "x16_video.h"
#include "cpu65816.h"
#ifdef CPU_DEBUGGER
#include "c02_debugger.h"
#define EXECUTE(cycles)     DBGExecute(cycles)
#else
#define EXECUTE(cycles)     (x16.c816 ? C816Execute(cycles) : C02Execute(cycles))
#endif

#define LINE_CYCLES         (X16_FRAME_CYCLES / VERA_LINES)

X16MACHINE x16;
static uint64_t lineEnd;                                                            // When this line will be over

/**
 * @brief      Start the machine, with memory but no ROM.
 *
 * @return     false if there isn't enough memory.
 */
bool X16Initialise(void) {
    if (!VERAInitialise() || !X16MemoryInitialise() ||                              // (The largest piece first)
        !X16VideoInitialise() || !X16SoundInitialise()) return false;
    X16RTCLoad();
    return true;
}

void X16Close(void) {
    X16StopRecording();
    X16CartridgeClose();
    X16EjectCard();
    X16SetShared(false);                                                            // Closes any files
}

/**
 * @brief      Reset it.
 *
 * @param[in]  hard  As if turned off and on : memory is cleared.
 */
void X16Reset(bool hard) {
    x16.clock = x16.runEnd = lineEnd;
    x16.resetWanted = x16.nmiWanted = x16.off = false;
    X16MemoryReset(hard);
    if (hard) for (int i = 0;i < VERA_RAM_SIZE;i++) VERAPoke(i,0);
    DOSReset();
    X16CPUReset();
    #ifdef CPU_DEBUGGER
    DBGSetC816(x16.c816);
    DBGAfterReset();
    #endif
    X16IOReset();
    X16TypeReset();
}

void X16PressNMI(void) { X16CPUNMI(); }
bool X16IsOff(void) { return x16.off; }
uint32_t X16GetFrameCount(void) { return x16.frames; }

/**
 * @brief      Run the CPU to the end of the line.
 */
static void KEEPINRAM(_RunLine)(void) {
    while (x16.clock < lineEnd) {
        uint32_t cycles = lineEnd - x16.clock;
        const uint32_t next = X16NextInterrupt(x16.clock);
        if (next < cycles) cycles = next;
        X16UpdateInterrupts(x16.clock);
        x16.runEnd = x16.clock + cycles;
        x16.clock += EXECUTE(cycles);
        if (__builtin_expect(X16IsStopped(),0)) {                                   // The shared directory uses STP.
            X16GetRegisters();DOSStopped();X16PutRegisters();
        }
        if (__builtin_expect(x16.resetWanted,0)) X16Reset(false);
        if (__builtin_expect(x16.nmiWanted,0)) { x16.nmiWanted = false;X16CPUNMI(); }
        if (x16.off || !COMAppRunning()) return;
    }
}

/**
 * @brief      Run a frame. Turned off, the CPU doesn't, but it can still be drawn.
 *
 * @param[in]  draw  Draw it as well
 */
void KEEPINRAM(X16RunFrame)(bool draw) {
    #ifdef CPU_DEBUGGER
    DBGNewFrame();
    #endif
    const uint64_t start = x16.clock;
    X16TypeFrame();
    X16SMCFrame();
    X16CardFrame();
    X16CartridgeFrame();
    X16RTCFrame();
    X16VideoStartFrame(draw);
    for (int line = 0;line < VERA_LINES;line++) {
        VERAStartLine(line);
        if (!x16.off) { lineEnd += LINE_CYCLES;_RunLine(); }
        X16VideoEndLine(line);
        X16SoundLine();
    }
    X16VideoEndFrame();
    X16SoundFrame();
    x16.frames++;
    X16CountCycles(x16.clock - start);
}
