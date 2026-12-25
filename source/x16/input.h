// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      input.h
//      Purpose :   The keys the emulator keeps for itself, the pads, and the mouse.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdbool.h>

void INPInitialise(void);
void INPUpdate(void);                                                               // Once a frame
bool INPResetWanted(void);
bool INPTurboWanted(void);                                                          // The same, for Ctrl-F12
void INPSetFirstPad(int n);                                                         // Which (0-3) is player 1. The others follow it
int INPGetFirstPad(void);
