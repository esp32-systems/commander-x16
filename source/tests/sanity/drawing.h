// *******************************************************************************************
//
//      Name :      drawing.h
//      Purpose :   The sanity check's pictures : see drawing.c
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************

#pragma once
#include "machine.h"

typedef enum { SCALE_MIXED,SCALE_COPIED,SCALE_HARDWARE } SCALING;                                  // The middle one of each three
typedef enum { PICTURE_TEXT,PICTURE_WORST,PICTURE_WORST_LOW,PICTURE_NONE } PICTURE;

void DRWInitialise(void);
void DRWSetUp(PICTURE picture);                                                     // Put it in video RAM
void DRWFrame(PICTURE picture,SCALING scaling,int scroll);
void DRWLabel(const char *text);                                                     // Text for the top line
void DRWTime(void);                                                                 // Time them all (on core 1)
extern uint8_t *drawRAM;                                                            // What is drawn : its own 128K here

#define SCL_LINES       (16)
void SCLInitialise(void);                                                           // The board's scaler (scaler.c)
uint16_t *SCLStrip(void);
void SCLSend(int y);
