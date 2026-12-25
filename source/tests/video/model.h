// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      model.h
//      Purpose :   A slow model of what VERA draws : see model.c
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include "vera_module.h"

void ModelLine(const uint8_t *vram,const VERADISPLAY *d,int y,int width,uint8_t *out);
