// *******************************************************************************************
//
//      Name :      cpuloops.h
//      Purpose :   The sanity check's 65C02 programs : see cpuloops.c
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************

#pragma once
#include "machine.h"

#define CPU_PROGRAMS    (7)

void CPUStart(const MAP *map,int program);
void CPURunFrame(const MAP *map,int *over);
const char *CPUName(int program);
bool CPUCheck(int program);
void CPUTimeLoops(void);
