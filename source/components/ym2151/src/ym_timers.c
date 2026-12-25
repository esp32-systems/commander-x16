// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ym_timers.c
//      Purpose :   The YM2151's two timers.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      They aren't run : when they are looked at, it is worked out how often each has ended since.
//
#include "ym2151_module.h"

typedef struct {
    uint32_t value;                                                                 // As written
    uint64_t end;                                                                   // The sample it will end at
    bool running,flagWanted,flag;
} TIMER;

static TIMER timer[2];                                                              // A and B

static uint32_t _Period(int which) {                                                // In samples
    return (which == 0) ? 1024 - timer[0].value : (256 - timer[1].value) * 16;
}

void YMTimerReset(void) {
    timer[0] = timer[1] = (TIMER){ 0 };
}

//
//      Bring them up to date.
//
static void _Update(uint64_t now) {
    for (int i = 0;i < 2;i++) {
        TIMER *t = &timer[i];
        if (!t->running || now < t->end) continue;
        const uint32_t period = _Period(i);
        t->end += ((now - t->end) / period + 1) * period;
        if (t->flagWanted) t->flag = true;
    }
}

/**
 * @brief      Write a register : $10 to $14. Any others are ignored.
 *
 * @param[in]  now   The time, in samples
 */
void YMTimerWrite(uint8_t reg,uint8_t data,uint64_t now) {
    if (reg < 0x10 || reg > 0x14) return;
    _Update(now);
    if (reg == 0x10) timer[0].value = (timer[0].value & 3) | (data << 2);
    if (reg == 0x11) timer[0].value = (timer[0].value & 0x3FC) | (data & 3);
    if (reg == 0x12) timer[1].value = data;
    if (reg == 0x14) {
        for (int i = 0;i < 2;i++) {
            TIMER *t = &timer[i];
            const bool run = (data >> i) & 1;
            if (run && !t->running) t->end = now + _Period(i);
            t->running = run;
            t->flagWanted = (data >> (i + 2)) & 1;
            if ((data >> (i + 4)) & 1) t->flag = false;
        }
    }
}

uint8_t YMTimerStatus(uint64_t now) {
    _Update(now);
    return (timer[0].flag ? 1 : 0) | (timer[1].flag ? 2 : 0);
}
