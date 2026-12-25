// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cpu65816.h
//      Purpose :   WDC 65C816 CPU emulation : its state, and the calls into it.
//      Date :      21st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

typedef struct {
    uint16_t a,x,y;                                                                 // A is the whole C (B:A)
    uint16_t s,d;                                                                   // Stack, direct page
    uint8_t dbr,pbr;                                                                // Data, program banks
    uint16_t pc;
    uint8_t p;                                                                      // N V M X D I Z C (M, X 1 in emulation)
    bool e;                                                                         // Emulation mode
    volatile uint8_t lines;                                                         // Interrupt lines, C816_LINE_xxx
    bool held;                                                                      // IRQ is asserted, but masked : not in lines
    bool waiting;                                                                   // WAI : until an interrupt line
    bool stopped;                                                                   // STP : until a reset
    bool breakHit;                                                                  // It stopped at one of these.
    int32_t breakAddress[2];                                                        // The debugger's : -1 for none
    uint64_t totalCycles;                                                           // Cycles run since the reset.
} C816STATE;

extern C816STATE c816;

#define C816_LINE_IRQ       (0x01)                                                  // IRQ line asserted
#define C816_LINE_NMI       (0x02)                                                  // NMI edge seen, not yet taken
#define C816_LINE_STOP      (0x04)                                                  // C816StopExecution() was called

#define C816_LINE_BREAK     (0x08)                                                  // There is a breakpoint.

#define C816_P_N            (0x80)                                                  // Status register bits.
#define C816_P_V            (0x40)
#define C816_P_M            (0x20)                                                  // Accumulator 8 bit (emulation : 1)
#define C816_P_X            (0x10)                                                  // Index 8 bit (emulation : B, pushed)
#define C816_P_D            (0x08)
#define C816_P_I            (0x04)
#define C816_P_Z            (0x02)
#define C816_P_C            (0x01)

void C816Reset(void);                                                               // In c816_execute.h, so
int C816Execute(int cycles);                                                        // in the application.
void C816SetIRQ(bool asserted);                                                     // In the library.
void C816NMI(void);
void C816StopExecution(void);
int C816Disassemble(uint16_t address,uint8_t (*read)(uint16_t),uint8_t *p,char *buffer);

extern const uint8_t c816Cycles[256];                                               // Base cycles of each opcode
