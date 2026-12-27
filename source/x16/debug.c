// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      debug.c
//      Purpose :   What the debugger shows of the X16.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Its pages are video RAM (2 of 64K), RAM banks (256) and ROM banks (256).
//

#include "x16.h"
#include "vera_module.h"
#include "debug.h"
#ifdef CPU_DEBUGGER
#include "c02_debugger.h"

#define VIDEO_PAGES     (2)
#define ALL_PAGES       (VIDEO_PAGES + 512)

static uint8_t _ReadPage(int page,uint16_t offset) {
    return (page < VIDEO_PAGES) ? VERAPeek((page << 16) | offset) : X16ReadBank(page - VIDEO_PAGES,offset);
}

/**
 * @brief      Its own lines : 1 to 3 have room for 9 characters, and the others 17.
 */
static void _Info(int line,char *buffer) {
    const VERADISPLAY *d = &vera.display;
    switch (line) {
        case 0: sprintf(buffer,"P0\t%05X\tST\t%+d",(unsigned)vera.port[0].address,(int)vera.port[0].step);break;
        case 1: sprintf(buffer,"P1\t%05X",(unsigned)vera.port[1].address);break;
        case 2: sprintf(buffer,"LN\t%d",vera.line);break;
        case 3: sprintf(buffer,"INT\t%X/%X",vera.enable,vera.status);break;
        case 4: sprintf(buffer,"L0\t%02X %02X %02X %s",d->layer[0].config,d->layer[0].mapBase,d->layer[0].tileBase,(d->video & 0x10) ? "ON" : "");break;
        case 5: sprintf(buffer,"L1\t%02X %02X %02X %s",d->layer[1].config,d->layer[1].mapBase,d->layer[1].tileBase,(d->video & 0x20) ? "ON" : "");break;
        case 6: sprintf(buffer,"SC\t%02X %02X\tFX\t%02X %s",d->hScale,d->vScale,vera.fxControl,(d->video & 0x40) ? "S" : "");break; // S : the sprites are on
    }
}

static void _Reset(void) { X16Reset(false); }

void DEBInitialise(void) {
    DBGSetMachine(X16ReadMemory,_Info,_Reset);
    DBGSetPages(_ReadPage,ALL_PAGES,0);
}

#else
void DEBInitialise(void) { }
#endif
