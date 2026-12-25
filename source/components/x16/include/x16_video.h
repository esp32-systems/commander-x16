// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      x16_video.h
//      Purpose :   The picture : drawing it from VERA's memory, on the other core.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>

bool X16VideoInitialise(void);
void X16VideoStartFrame(bool draw);
void X16VideoEndLine(int line);
void X16VideoEndFrame(void);
bool X16VideoReady(void);                                                           // It has finished the last one.
void X16RedrawAll(void);
void X16VideoFlush(void);                                                           // Do all that is queued, now

//
//      x16_scaler.c
//
#define X16_STRIP           (16)                                                    // Lines
bool X16ScalerAllocate(void);
bool X16ScalerInitialise(void);
uint16_t *X16ScalerStrip(void);                                                     // 640 across, 5, 6 and 5 bit colours
void X16ScalerForget(void);
void X16ScalerSet(bool scaled);
void X16ScalerSend(int y);
void X16ScalerWait(void);
uint8_t *X16FrameBuffer(void);                                                      // (Without waiting for the drawing)
