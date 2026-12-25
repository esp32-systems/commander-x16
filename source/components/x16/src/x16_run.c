// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      x16_run.c
//      Purpose :   The X16 in real time : its speed, pausing, and what it is doing.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "x16_local.h"
#include "x16_video.h"
#include "sound_module.h"
#ifdef CPU_DEBUGGER
#include "c02_debugger.h"
#endif

#define SEEN_US         (16000)                                                     // Faster than real, a frame is only
                                                                                    // drawn this often.

#define LATE_US         (32000)                                                     // and this often when it is late

static int speed = 1;                                                               // Times real speed, 0 for flat out
static bool paused = false;
static uint32_t framesLeft = 0;                                                     // Paused, but run these first.
static bool drawNext = false;                                                       // Whatever else, draw the next.
static uint64_t startTime = 0,ticksSince = 0;                                       // The next frame is due at the start + these.
static X16STATISTICS statistics;
static uint64_t frameDue = 0,frameClock = 0;                                        // This frame's, at real speed. 0 if it isn't

/**
 * @brief      Start timing again from now, as the speed has changed or it was stopped.
 */
static void _StartAgain(void) {
    startTime = COMClockMicroseconds();ticksSince = 0;
}

/**
 * @brief      Set the speed.
 *
 * @param[in]  times  Times real speed, 0 for flat out
 */
void X16SetSpeed(int times) {
    speed = (times < 0) ? 0 : (times > X16_MAX_SPEED) ? X16_MAX_SPEED : times;
    _StartAgain();
}

int X16GetSpeed(void) { return speed; }

/**
 * @brief      Stop the machine and its sound, or start them again.
 */
void X16Pause(bool on) {
    paused = on;framesLeft = 0;
    SNDMute(on);
    _StartAgain();
}

bool X16IsPaused(void) { return paused; }

/**
 * @brief      Run some frames, then pause.
 */
void X16RunFrames(uint32_t frames) {
    X16Pause(true);
    framesLeft = frames;
}

uint32_t X16FramesLeft(void) { return framesLeft; }

/**
 * @brief      Draw the next frame, even if there isn't time (for a picture of it).
 */
void X16DrawNextFrame(void) { drawNext = true;X16RedrawAll(); }

const X16STATISTICS *X16GetStatistics(void) { return &statistics; }

/**
 * @brief      Run a frame if it is time for one. Call it all the time.
 *
 * @return     true if it did.
 */
bool KEEPINRAM(X16Update)(void) {
    static uint64_t lastDrawn = 0;
    if (paused && framesLeft == 0) return false;
    const int frameTicks = X16_FRAME_CYCLES;
    const uint64_t frameTime = frameTicks / X16_CLOCK_MHZ;
    uint64_t now = COMClockMicroseconds();
    bool draw = true;
    if (speed != 0) {
        uint64_t due = startTime + ticksSince / (X16_CLOCK_MHZ * speed);
        if (now < due) return false;
        if (now - due > frameTime * 10) { _StartAgain();due = now; }                // Far too late : start again from here.
        draw = now - due < frameTime;                                               // A frame late : don't draw this one, but
        if (now - lastDrawn >= LATE_US) draw = true;                                // always show some.
    }
    if (speed != 1) draw = now - lastDrawn >= SEEN_US;
    if (!X16VideoReady()) draw = false;                                              // The machine never waits for the picture
    if (drawNext) { drawNext = false;draw = true; }
    #ifdef CPU_DEBUGGER
    static bool wasShowing = false;                                                 // The debugger's screen is on the display :
    bool showing = DBGIsShowing();                                                  // don't draw over it, and draw everything
    if (showing) draw = false;                                                      // when it goes.
    if (wasShowing && !showing) X16RedrawAll();
    wasShowing = showing;
    #endif
    if (draw) {                                                                     // At other speeds count from when it was due,
        bool onTime = (speed != 1 && now - lastDrawn < SEEN_US * 2);                // or long frames are shown too seldom.
        lastDrawn = onTime ? lastDrawn + SEEN_US : now;
        statistics.drawn++;
    }
    frameDue = (speed == 1) ? startTime + ticksSince / X16_CLOCK_MHZ : 0;frameClock = x16.clock;
    X16RunFrame(draw);
    frameDue = 0;
    ticksSince += frameTicks;
    statistics.frames++;
    int taken = COMClockMicroseconds() - now;
    statistics.busy += taken;
    if (framesLeft != 0) framesLeft--;
    return true;
}

/**
 * @brief      Count cycles run (the machine calls this).
 */
void KEEPINRAM(X16CountCycles)(int cycles) { statistics.cycles += cycles; }

/**
 * @brief      When a cycle of the frame being run should happen, so that something can wait without making the
 *             machine late.
 *
 * @return     Microseconds, or 0 if it isn't at real speed
 */
uint64_t X16TimeOf(uint64_t clock) {
    return (frameDue == 0) ? 0 : frameDue + (clock - frameClock) / X16_CLOCK_MHZ;
}

/**
 * @brief      Time spent waiting in a frame isn't being busy.
 */
void X16CountWait(int us) { statistics.busy -= us; }

/**
 * @brief      The figures at $9FA0, for programs that test the emulator (tests/stress) : "TW", then 16 bit
 *             counts of frames drawn, frames, milliseconds, and hundredths of a frame's time busy. There is
 *             nothing there on a real X16.
 */
uint8_t X16ReadFigures(int reg) {
    static uint16_t value = 0;
    if (reg < 2) return "TW"[reg];
    if ((reg & 1) == 0) switch (reg) {                                              // The low byte keeps the high one.
        case 2:  value = statistics.drawn;break;
        case 4:  value = statistics.frames;break;
        case 6:  value = COMClockMicroseconds() / 1000;break;
        case 8:  value = statistics.busy * X16_CLOCK_MHZ * 100 / X16_FRAME_CYCLES;break;
        default: value = 0;break;
    }
    const uint8_t data = value;
    value >>= 8;
    return data;
}
