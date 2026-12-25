// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      x16_local.h
//      Purpose :   The Commander X16 : what its files share.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include "x16_module.h"
#include "cpu65c02.h"
#include "via_module.h"
#include "vera_module.h"

typedef struct {
    uint64_t clock;                                                                 // Cycles, up to the start of this run
    uint64_t runEnd;                                                                // and to where it was asked to get to
    uint64_t now;                                                                   // When VERA was last used
    uint32_t frames;
    VIA via1,via2;
    bool resetWanted,nmiWanted,off;                                                 // Asked of the SMC
    bool c816;                                                                      // It has a 65C816. Set by a reset
} X16MACHINE;

extern X16MACHINE x16;
extern uint8_t *lowRAM;                                                             // $0000-$9FFF

//
//      x16_memory.c : the memory map, and the CPU in it.
//
bool X16MemoryInitialise(void);
void X16MemoryReset(bool clear);
void X16SetBankPointers(void);                                                      // From $0000 and $0001

uint8_t X16BusRead(uint16_t address);                                               // As the CPU does, side effects and all
void X16SetROMBank(int bank,uint8_t *memory,bool canWrite);                         // A cartridge's. NULL for nothing there
uint8_t *X16GetROM(int bank);                                                       // The ROM itself
int X16GetROMBank(void);                                                            // The one selected

//
//      dos.c : the shared directory.
//
bool DOSStopped(void);                                                              // STP : true if it was for this
void DOSReset(void);

//
//      x16_io.c : $9F00 to $9FFF. Each is given the time.
//
uint8_t X16ReadIO(uint16_t address,uint64_t now);
void X16WriteIO(uint16_t address,uint8_t data,uint64_t now);
void X16IOReset(void);
void X16UpdateInterrupts(uint64_t now);                                             // Is anything asking for one ?
uint32_t X16NextInterrupt(uint64_t now);                                            // How long a run can be

//
//      x16_sound.c : what the CPU sees of the sound, and making it.
//
bool X16SoundInitialise(void);
void X16SoundReset(void);
uint8_t X16ReadYM(uint64_t now);
void X16WriteYM(int reg,uint8_t data,uint64_t now);
bool X16IsFIFOLow(uint64_t now);                                                    // The PCM's
uint32_t X16CyclesToFIFOLow(uint64_t now);                                          // Until it is. A lot if it is, or won't be
void X16SoundLine(void);                                                            // Each line : the machine has got to here
void X16SoundFrame(void);

//
//      x16_i2c.c : the bus, on VIA 1's port A. The two chips on it are x16_smc.c and x16_rtc.c.
//
typedef struct {
    uint8_t address;
    bool (*start)(bool reading);                                                    // false : no answer
    void (*write)(uint8_t data);
    uint8_t (*read)(void);
    void (*stop)(void);
} I2CDEVICE;

extern const I2CDEVICE smcDevice,rtcDevice;
void X16I2CReset(void);
void X16I2CLines(bool data,bool clock);                                             // As the VIA drives them
bool X16I2CData(void);                                                              // What the chips do to the data line

void X16SMCReset(void);
void X16SMCFrame(void);                                                             // Each frame : keys that repeat
void X16RTCReset(void);
void X16RTCFrame(void);
void X16RTCLoad(void);                                                              // Its memory, from a file
void X16CardFrame(void);                                                            // x16_sdcard.c
void X16CartridgeFrame(void);                                                       // x16_cartridge.c
void X16CartridgeClose(void);
uint8_t X16ReadFigures(int reg);
void X16CPUReset(void);                                                             // x16_cpu.c
void X16CPUNMI(void);
void X16SetIRQ(bool on);
void X16StopCPU(void);
void X16CountCycles(int cycles);                                                    // x16_run.c
uint64_t X16TimeOf(uint64_t clock);                                                 // When a cycle of this frame is due, or 0
void X16CountWait(int us);
void X16TypeFrame(void);                                                            // x16_type.c, each frame
void X16TypeReset(void);
