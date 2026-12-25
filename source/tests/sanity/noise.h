// *******************************************************************************************
//
//      Name :      noise.h
//      Purpose :   The sanity check's sound : see noise.c
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************

#pragma once
#include "machine.h"

#define FM_RATE         (55930)                                                     // Samples a second
#define PSG_RATE        (48828)

void NSEInitialise(void);
void NSEMakeFM(int32_t *left,int32_t *right,int samples);                           // Added to what is there
void NSEMakePSG(int32_t *left,int32_t *right,int samples);
void NSEFrame(void);                                                                // A frame's worth of both
void NSEMillisecond(void);                                                          // The same, for a thousandth of a second
void NSETime(void);
