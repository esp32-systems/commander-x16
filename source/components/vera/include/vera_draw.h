// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      vera_draw.h
//      Purpose :   VERA's drawing : a line of its layers and sprites, as colour numbers.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include "vera_module.h"

bool VERADrawInitialise(void);
void VERADrawSprite(uint32_t address,uint8_t data);                                 // Sprite memory has been written
void VERADrawStart(const VERADISPLAY *d,int width);                                 // A frame : its layers' kinds and size
const uint8_t *VERADrawLine(const VERADISPLAY *d,int y);                            // One of its lines, before it is scaled

#define VERA_LAYER_0        (0x10)                                                  // In DC_VIDEO
#define VERA_LAYER_1        (0x20)
#define VERA_SPRITES_ON     (0x40)
