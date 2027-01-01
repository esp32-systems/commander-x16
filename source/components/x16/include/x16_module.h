// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      x16_module.h
//      Purpose :   The Commander X16, for the application, the menu, control.py and the debugger.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "common_module.h"

#define X16_CLOCK_MHZ       (8)
#define X16_FRAME_CYCLES    (134400)
#define X16_MAX_SPEED       (16)
#define X16_ROM_BANKS       (32)                                                    // 16K each. Above them, a cartridge's
#define X16_RAM_BANKS       (256)                                                   // 8K each, if it has 2MB

typedef struct {
    uint64_t cycles,busy;                                                           // CPU's, and microseconds spent
    uint32_t frames,drawn;
} X16STATISTICS;

bool X16Initialise(void);                                                           // false if there isn't the memory
void X16LoadROM(const uint8_t *data,int size);                                      // From bank 0. The rest are empty.
void X16SetC816(bool on);                                                           // A 65C816, from the next reset
bool X16GetC816(void);
bool X16IsC816(void);                                                               // It has one now
bool X16IsStopped(void);                                                            // By STP
void X16GetRegisters(void);                                                         // To c02, from the 65C816 if it has one,
void X16PutRegisters(void);                                                         // and back.
void X16SetMemory(int banks);                                                       // 64 or 256 (512K or 2MB)
int X16GetMemory(void);
void X16Reset(bool hard);                                                           // true clears memory too
void X16SetShared(bool on);                                                         // Device 8 is the storage's files, or an SD card
bool X16IsShared(void);
void X16SetSharedDirectory(const char *name);                                       // Which files : a directory. Before the above
const char *X16GetSharedDirectory(void);                                            // On the board it is /software/commander-x16 to start with
bool X16InsertCard(const char *name);                                               // An SD card image, on the storage
void X16EjectCard(void);
const char *X16GetCard(void);                                                       // "" if there isn't one
int X16NewCard(const char *name,int megabytes);                                     // Make an empty one : 0 or an error
bool X16InsertCartridge(const char *name);                                          // A file on the storage. Then reset
void X16RemoveCartridge(void);
const char *X16GetCartridge(void);                                                  // "" if there isn't one
void X16Close(void);                                                                // Before the program ends : save things
void X16PressNMI(void);
bool X16IsOff(void);                                                                // A program turned it off. A reset turns it on.
void X16RunFrame(bool draw);                                                        // One frame, now
uint32_t X16GetFrameCount(void);

bool X16Update(void);                                                               // Real time : call it all the time
void X16SetSpeed(int times);                                                        // 0 is flat out
int X16GetSpeed(void);
void X16Pause(bool on);
bool X16IsPaused(void);
void X16RunFrames(uint32_t frames);                                                 // Then pause
uint32_t X16FramesLeft(void);
void X16DrawNextFrame(void);
void X16SetScaled(bool on);                                                         // 1.5 times, or 640 x 480 in the middle
bool X16IsScaled(void);
const X16STATISTICS *X16GetStatistics(void);

//
//      As the CPU sees it now, but with no side effects : reading VERA's ports doesn't step them.
//
uint8_t X16ReadMemory(uint16_t address);
void X16WriteMemory(uint16_t address,uint8_t data);
uint8_t X16ReadBank(int bank,uint16_t offset);                                      // RAM banks, then ROM's from 256
void X16WriteBank(int bank,uint16_t offset,uint8_t data);

void X16MakeSound(int16_t *stereo,int frames);                                      // The sound source, at 48kHz
bool X16StartRecording(const char *name);                                           // The sound, to a .wav (on the PC), and
void X16StopRecording(void);                                                        // not played. Exact at any speed

void X16KeyChanged(uint8_t usbCode,uint8_t modifiers,bool isDown);                  // From any task
void X16MouseMoved(int dx,int dy,int wheel,uint8_t buttons);                        // dy is down, buttons left right middle

//
//      The pads : buttons in the order they are sent, or -1 for no pad.
//
#define X16_PADS            (4)
#define X16_PAD_B           (0x8000)
#define X16_PAD_Y           (0x4000)
#define X16_PAD_SELECT      (0x2000)
#define X16_PAD_START       (0x1000)
#define X16_PAD_UP          (0x0800)
#define X16_PAD_DOWN        (0x0400)
#define X16_PAD_LEFT        (0x0200)
#define X16_PAD_RIGHT       (0x0100)
#define X16_PAD_A           (0x0080)
#define X16_PAD_X           (0x0040)
#define X16_PAD_L           (0x0020)
#define X16_PAD_R           (0x0010)
void X16SetPad(int pad,int buttons);

void X16TypeText(const char *text);                                                 // Once BASIC is ready
int X16PutProgram(const uint8_t *data,int size);                                    // Where its first two bytes say : that address
void X16StartProgram(uint8_t *data,int size,bool run);                              // Once BASIC is ready. It is freed.
