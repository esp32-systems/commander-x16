// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      vera_module.h
//      Purpose :   VERA : its registers, its video RAM, and the two ports to it.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "common_module.h"

#define VERA_RAM_SIZE       (0x20000)
#define VERA_LINES          (525)                                                   // In a frame, 480 of them shown
#define VERA_SHOWN          (480)
#define VERA_PSG            (0x1F9C0)                                               // In video RAM, written there too
#define VERA_PALETTE        (0x1FA00)
#define VERA_SPRITES        (0x1FC00)

#define VERA_INT_VSYNC      (0x01)                                                  // In IEN and ISR
#define VERA_INT_LINE       (0x02)
#define VERA_INT_SPRITES    (0x04)                                                  // (Never happens : no collisions)
#define VERA_INT_AUDIO      (0x08)

typedef struct {
    uint32_t address;                                                               // 17 bits
    int32_t step;                                                                   // Added after each access
    uint8_t high;                                                                   // $9F22, all but the address bit
    uint8_t data;                                                                   // Fetched already, to be read
} VERAPORT;

typedef struct {                                                                    // What a line is drawn from
    uint8_t config,mapBase,tileBase;
    uint16_t hScroll,vScroll;
} VERALAYER;

typedef struct {
    VERALAYER layer[2];
    uint8_t video,hScale,vScale,border;                                             // DCSEL 0
    uint8_t hStart,hStop,vStart,vStop;                                              // DCSEL 1, as written
} VERADISPLAY;

typedef struct {
    uint8_t *ram;                                                                   // 128K, starting at a multiple of 16
    VERAPORT port[2];
    uint8_t control;                                                                // CTRL : DCSEL and ADDRSEL
    uint8_t enable,status;                                                          // IEN (its low 4 bits), ISR
    uint16_t irqLine,line;                                                          // Which interrupts, and being shown
    VERADISPLAY display;
    uint8_t spiData,spiControl;                                                     // The last byte in, and $9F3F
    uint8_t soundControl,soundRate;                                                 // $9F3B, $9F3C
    uint8_t affine;                                                                 // DATA1 is a turned picture : an AFFINE_, or 0
    uint8_t fxControl;                                                              // DCSEL 2. Not 0 : the ports are slower.
    bool changed;                                                                   // Something seen has, since the drawing looked
} VERA;

extern VERA vera;

//
//      Something on the SPI port : given a byte, it gives one back. Without one, $FF.
//
typedef uint8_t (*VERASPI)(uint8_t data);
extern VERASPI veraSPI;
extern void (*veraSPISelect)(bool on);

bool VERAInitialise(void);                                                          // Allocates the video RAM
void VERAReset(void);
uint8_t VERARead(int reg);                                                          // 0-31, as the CPU does ($9F20 on)
void VERAWrite(int reg,uint8_t data);
void VERAStartLine(int line);                                                       // It is showing this one : interrupts
bool VERAInterrupt(void);                                                           // Is it asking for one ?
void VERAFXPrepare(void);                                                           // $9F22 has changed
uint8_t VERAFXRead(int n);                                                          // DATA0 or 1, when fxControl isn't 0
void VERAFXWrite(int n,uint8_t data);
uint8_t VERAPeek(uint32_t address);                                                 // Video RAM, for tools
void VERAPoke(uint32_t address,uint8_t data);

//
//      The colours and sprites have their own memory : whoever does the drawing provides this, and is
//      told of each byte written there.
//
void VERAVideoWrite(uint32_t address,uint8_t data);
void VERAVideoMoving(void);                                                         // As that is : a layer's map or tiles will move

//
//      The sound is made somewhere else, later. So whoever does that also provides this, and is told of
//      each write to the PSG (0-63), to the PCM's registers, and of a reset. The rest is for it to use.
//
#define VERA_SOUND_PCM      (64)                                                    // AUDIO_CTRL, AUDIO_RATE, AUDIO_DATA
#define VERA_SOUND_RATE     (65)
#define VERA_SOUND_DATA     (66)
                                                                                    // (that is only how many more bytes)
#define VERA_SOUND_RESET    (67)
#define VERA_FIFO           (4095)                                                  // The most in the PCM's FIFO
#define VERA_FIFO_LOW       (1024)                                                  // Fewer than this is low
#define VERA_SOUND_CLOCKS   (512)                                                   // Of 25MHz, a sample : 48,828 a second

#define VERA_FIFO_SPACE     (32768)                                                 // What is played can be well behind
extern uint8_t *veraFIFO;                                                           // The data itself, put there by whoever
                                                                                    // is told of it, in order, going round
void VERASoundWrite(int what,uint8_t data);
uint8_t VERASoundControl(void);                                                     // What AUDIO_CTRL reads as

void VERASoundReset(void);                                                          // vera_sound.c : it makes it
void VERASoundDo(int what,uint8_t data);                                            // One of the above writes
void VERASoundMake(int16_t *left,int16_t *right,int samples,bool hold);             // Half as loud as VERA. Hold the PCM ?
void VERASoundSkip(int samples);                                                    // As if they had been played
int VERASoundFIFO(void);                                                            // Bytes in it, as the sound has got to
