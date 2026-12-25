// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ym2151_module.h
//      Purpose :   The YM2151 : 8 channels, each of 4 sine waves that change each other's phase (FM).
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#ifndef YM2151_MODULE_H
#define YM2151_MODULE_H

#include <stdint.h>
#include <stdbool.h>

#define YM_CLOCK            (3579545)                                               // Hz
#define YM_CLOCKS_A_SAMPLE  (64)                                                    // So 55,930 samples a second
#define YM_BUSY_CLOCKS      (64)                                                    // After data is written

//
//      The sound (ym2151.c) : not the timers, nor being busy.
//
void YMInitialise(void);
void YMReset(void);
void YMWrite(uint8_t reg,uint8_t data);
void YMMake(int16_t *left,int16_t *right,int samples);                              // At its own rate
void YMSkip(int samples);                                                           // As if they had been played

//
//      The timers (ym_timers.c), whose flags the CPU can read. They are told the time, in samples.
//
void YMTimerReset(void);
void YMTimerWrite(uint8_t reg,uint8_t data,uint64_t now);
uint8_t YMTimerStatus(uint64_t now);                                                // Bit 0 timer A, bit 1 timer B

#endif
