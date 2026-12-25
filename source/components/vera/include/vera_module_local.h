// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      vera_module_local.h
//      Purpose :   VERA : what its files share.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>

extern const uint16_t veraDefaultPalette[256];                                      // $RGB

//
//      vera.c and vera_fx.c
//
void VERAStore(uint32_t address,uint8_t data);                                      // Write video RAM, and what else is there
void VERAFXReset(void);
uint8_t VERAFXSetLow(uint8_t old,uint8_t data);
void VERAFXSetRegister(int select,int reg,uint8_t data);
int VERAFXGetRegister(int select,int reg);
