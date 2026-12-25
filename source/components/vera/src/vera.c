// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      vera.c
//      Purpose :   VERA : its registers, its video RAM, and the two ports to it.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      From VERA's source, v48.0.1 : top.v has the registers, addr_data.v the ports.
//
//      A port fetches ahead. Setting its address, or using it, reads the byte at the address it
//      then has, and that is what the next read gives, even if the byte is changed before then by
//      the other port.
//

#include <string.h>
#include <stdlib.h>
#include "vera_module.h"
#include "vera_module_local.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif
#ifdef _WIN32
#include <malloc.h>
#define aligned_alloc(align,size) _aligned_malloc(size,align)                       // (It is never freed.)
#endif

VERA vera;
VERASPI veraSPI = NULL;
void (*veraSPISelect)(bool on) = NULL;

static const int16_t steps[16] = { 0,1,2,4,8,16,32,64,128,256,512,40,80,160,320,640 };

#define VERSION(n)      ("V\x30\x00\x01"[n])                                        // 48.0.1

/**
 * @brief      Allocate the video RAM : in the board's internal RAM.
 *
 * @return     false if there isn't any.
 */
bool VERAInitialise(void) {
    #ifdef RUNTIME
    vera.ram = aligned_alloc(64,VERA_RAM_SIZE + 64);
    #else
    vera.ram = heap_caps_aligned_alloc(64,VERA_RAM_SIZE + 64,MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    #endif
    if (vera.ram == NULL) return false;                                             // (Drawing can read a little after the end.)
    memset(vera.ram,0,VERA_RAM_SIZE);
    return true;
}

/**
 * @brief      Reset, as CTRL's bit 7 does : the registers and the palette. Video RAM is kept.
 */
void VERAReset(void) {
    uint8_t *ram = vera.ram;
    memset(&vera,0,sizeof(vera));
    vera.ram = ram;
    vera.display.video = 8;                                                         // (240P is set, as the source has it.)
    vera.display.hScale = vera.display.vScale = 128;
    vera.display.hStop = 640 >> 2;vera.display.vStop = 480 >> 1;
    for (int i = 0;i < 512;i++) VERAVideoWrite(VERA_PALETTE + i,veraDefaultPalette[i >> 1] >> ((i & 1) ? 8 : 0));
    VERAFXReset();
    VERASoundWrite(VERA_SOUND_RESET,0);
    vera.changed = true;
}

//
//      Something written to $1F9C0 or above : sound, colours and sprites have their own memory,
//      which this is also written to. It can't be read back, only video RAM can.
//
static void KEEPINRAM(_WriteSpecial)(uint32_t address,uint8_t data) {
    if (address >= VERA_PALETTE) VERAVideoWrite(address,data);
    else VERASoundWrite(address - VERA_PSG,data);
}

static inline __attribute__((always_inline)) void _Store(uint32_t address,uint8_t data) {
    vera.ram[address] = data;
    vera.changed = true;
    if (__builtin_expect(address >= VERA_PSG,0)) _WriteSpecial(address,data);
}

void KEEPINRAM(VERAStore)(uint32_t address,uint8_t data) { _Store(address,data); }

static inline __attribute__((always_inline)) void _Next(VERAPORT *p) {              // Step it, and fetch from there.
    p->address = (p->address + p->step) & (VERA_RAM_SIZE - 1);
    p->data = vera.ram[p->address];
}

#define SPI_SELECT      (0x01)
#define SPI_SLOW        (0x02)
#define SPI_AUTO        (0x04)                                                      // Reading sends another $FF.

//
//      A transfer is done at once, so it is never busy.
//
static void KEEPINRAM(_Transfer)(uint8_t data) {
    vera.spiData = (veraSPI != NULL && (vera.spiControl & SPI_SELECT)) ? veraSPI(data) : 0xFF;
}

static void KEEPINRAM(_SetAddress)(int reg,uint8_t data) {
    VERAPORT *p = &vera.port[vera.control & 1];
    if (reg == 0) {
        if (vera.fxControl != 0 && (vera.control & 1)) data = VERAFXSetLow(p->address,data);
        p->address = (p->address & 0x1FF00) | data;
    }
    if (reg == 1) p->address = (p->address & 0x100FF) | (data << 8);
    if (reg == 2) {
        p->address = (p->address & 0xFFFF) | ((data & 1) << 16);
        p->high = data & 0xFE;
        p->step = (data & 8) ? -steps[data >> 4] : steps[data >> 4];
        if (vera.fxControl != 0) VERAFXPrepare();
    }
    p->data = vera.ram[p->address];
}

/**
 * @brief      Read a register.
 */
uint8_t KEEPINRAM(VERARead)(int reg) {
    const VERAPORT *selected = &vera.port[vera.control & 1];
    const int dcsel = vera.control >> 1;
    const VERADISPLAY *d = &vera.display;
    if (dcsel >= 2 && reg >= 0x09 && reg <= 0x0C) {
        const int value = VERAFXGetRegister(dcsel,reg - 0x09);
        return (value >= 0) ? value : VERSION(reg - 0x09);
    }
    switch (reg) {
        case 0x00:  return selected->address;
        case 0x01:  return selected->address >> 8;
        case 0x02:  return selected->high | (selected->address >> 16);
        case 0x03:
        case 0x04: {
            if (__builtin_expect(vera.fxControl != 0,0)) return VERAFXRead(reg - 3);
            VERAPORT *p = &vera.port[reg - 3];
            const uint8_t data = p->data;
            _Next(p);
            return data;
        }
        case 0x05:  return vera.control;
        case 0x06:  return vera.enable | ((vera.irqLine >> 1) & 0x80) | ((vera.line >> 2) & 0x40);
        case 0x07:  return vera.status;
        case 0x08:  return vera.line;
        case 0x09:  return (dcsel == 0) ? d->video | ((vera.line & 1) << 7) : d->hStart;
        case 0x0A:  return (dcsel == 0) ? d->hScale : d->hStop;
        case 0x0B:  return (dcsel == 0) ? d->vScale : d->vStart;
        case 0x0C:  return (dcsel == 0) ? d->border : d->vStop;
    }
    if (reg >= 0x0D && reg <= 0x1A) {
        const VERALAYER *l = &d->layer[reg >= 0x14];
        switch ((reg - 0x0D) % 7) {
            case 0: return l->config;
            case 1: return l->mapBase;
            case 2: return l->tileBase;
            case 3: return l->hScroll;
            case 4: return l->hScroll >> 8;
            case 5: return l->vScroll;
            case 6: return l->vScroll >> 8;
        }
    }
    if (reg == 0x1E) {
        const uint8_t data = vera.spiData;
        if (vera.spiControl & SPI_AUTO) _Transfer(0xFF);
        return data;
    }
    if (reg == 0x1F) return vera.spiControl;
    if (reg == 0x1B) return VERASoundControl();
    return (reg == 0x1C) ? vera.soundRate : 0;
}

static void KEEPINRAM(_WriteLayer)(VERALAYER *l,int reg,uint8_t data) {
    switch (reg) {
        case 0: l->config = data;break;
        case 1: if (l->mapBase != data) VERAVideoMoving();
                l->mapBase = data;break;
        case 2: if (l->tileBase != data) VERAVideoMoving();
                l->tileBase = data;break;
        case 3: l->hScroll = (l->hScroll & 0xF00) | data;break;
        case 4: l->hScroll = (l->hScroll & 0x0FF) | ((data & 15) << 8);break;
        case 5: l->vScroll = (l->vScroll & 0xF00) | data;break;
        case 6: l->vScroll = (l->vScroll & 0x0FF) | ((data & 15) << 8);break;
    }
    vera.changed = true;
}

static void KEEPINRAM(_WriteDisplay)(int reg,uint8_t data) {                        // $9F29 to $9F2C
    VERADISPLAY *d = &vera.display;
    const int dcsel = vera.control >> 1;
    if (dcsel == 0) {
        if (reg == 0) d->video = data & 0x7F;
        if (reg == 1) d->hScale = data;
        if (reg == 2) d->vScale = data;
        if (reg == 3) d->border = data;
        vera.changed = true;
    }
    if (dcsel == 1) {
        if (reg == 0) d->hStart = data;
        if (reg == 1) d->hStop = data;
        if (reg == 2) d->vStart = data;
        if (reg == 3) d->vStop = data;
        vera.changed = true;
    }
    if (dcsel >= 2 && dcsel <= 6) VERAFXSetRegister(dcsel,reg,data);
}

/**
 * @brief      Write a register.
 */
void KEEPINRAM(VERAWrite)(int reg,uint8_t data) {
    switch (reg) {
        case 0x00:  case 0x01:  case 0x02:
            _SetAddress(reg,data);break;
        case 0x03:  case 0x04: {
            if (__builtin_expect(vera.fxControl != 0,0)) { VERAFXWrite(reg - 3,data);break; }
            VERAPORT *p = &vera.port[reg - 3];
            _Store(p->address,data);
            _Next(p);
            break;
        }
        case 0x05:
            if (data & 0x80) VERAReset(); else vera.control = data;
            break;
        case 0x06:
            vera.enable = data & 15;
            vera.irqLine = (vera.irqLine & 0xFF) | ((data & 0x80) << 1);
            break;
        case 0x07:  vera.status &= ~(data & 7);break;                               // 1s clear them, but not the sound's.
        case 0x08:  vera.irqLine = (vera.irqLine & 0x100) | data;break;
        case 0x09:  case 0x0A:  case 0x0B:  case 0x0C:
            _WriteDisplay(reg - 0x09,data);break;
        case 0x1B:  VERASoundWrite(VERA_SOUND_PCM,data);vera.soundControl = data & 0x3F;break;
        case 0x1C:  VERASoundWrite(VERA_SOUND_RATE,data);vera.soundRate = data;break;
        case 0x1D:  VERASoundWrite(VERA_SOUND_DATA,data);break;
        case 0x1E:  _Transfer(data);break;
        case 0x1F: {
            const bool changed = ((vera.spiControl ^ data) & SPI_SELECT) != 0;
            vera.spiControl = data & (SPI_SELECT | SPI_SLOW | SPI_AUTO);
            if (changed && veraSPISelect != NULL) veraSPISelect((data & SPI_SELECT) != 0);
            break;
        }
        default:
            if (reg >= 0x0D && reg <= 0x1A) _WriteLayer(&vera.display.layer[reg >= 0x14],(reg - 0x0D) % 7,data);
            break;
    }
}

/**
 * @brief      It starts to show a line, or one of those in the vertical blank.
 */
void KEEPINRAM(VERAStartLine)(int line) {
    vera.line = (line > 511) ? 511 : line;
    if (line == vera.irqLine) vera.status |= VERA_INT_LINE;
    if (line == VERA_SHOWN) vera.status |= VERA_INT_VSYNC;
}

bool KEEPINRAM(VERAInterrupt)(void) { return (vera.status & vera.enable & 15) != 0; }

uint8_t VERAPeek(uint32_t address) { return vera.ram[address & (VERA_RAM_SIZE - 1)]; }
void VERAPoke(uint32_t address,uint8_t data) { _Store(address & (VERA_RAM_SIZE - 1),data); }
