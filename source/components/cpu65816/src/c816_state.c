// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c816_state.c
//      Purpose :   WDC 65C816 : its state, interrupt lines and cycle table.
//      Date :      21st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "cpu65816.h"

C816STATE c816;

/**
 * @brief      Set the IRQ line (level : held until the device clears it).
 */
void C816SetIRQ(bool asserted) {
    if (asserted) c816.lines |= C816_LINE_IRQ; else { c816.lines &= ~C816_LINE_IRQ;c816.held = false; }
}

/**
 * @brief      An NMI (edge : taken once).
 */
void C816NMI(void) {
    c816.lines |= C816_LINE_NMI;
}

/**
 * @brief      End C816Execute() after the instruction running now.
 */
void C816StopExecution(void) {
    c816.lines |= C816_LINE_STOP;
}

//
//      Base cycles of each opcode (W65C816S data sheet) : 8 bit accumulator and index, the
//      direct page register's low byte 0, no page crossed, branches not taken, native mode.
//      Added when run : a cycle a byte for 16 bit data (two for read-modify-write), one if
//      the direct page register's low byte is not 0, one for an indexed read across a page
//      (always, with 16 bit index registers), branches taken (and across a page in
//      emulation mode), interrupts and RTI in native mode.
//
const uint8_t c816Cycles[256] = {
//  0 1 2 3 4 5 6 7 8 9 A B C D E F
    7,6,7,4,5,3,5,6,3,2,2,4,6,4,6,5,                                                // 0x
    2,5,5,7,5,4,6,6,2,4,2,2,6,4,7,5,                                                // 1x
    6,6,8,4,3,3,5,6,4,2,2,5,4,4,6,5,                                                // 2x
    2,5,5,7,4,4,6,6,2,4,2,2,4,4,7,5,                                                // 3x
    6,6,2,4,7,3,5,6,3,2,2,3,3,4,6,5,                                                // 4x
    2,5,5,7,7,4,6,6,2,4,3,2,4,4,7,5,                                                // 5x
    6,6,6,4,3,3,5,6,4,2,2,6,5,4,6,5,                                                // 6x
    2,5,5,7,4,4,6,6,2,4,4,2,6,4,7,5,                                                // 7x
    2,6,4,4,3,3,3,6,2,2,2,3,4,4,4,5,                                                // 8x
    2,6,5,7,4,4,4,6,2,5,2,2,4,5,5,5,                                                // 9x
    2,6,2,4,3,3,3,6,2,2,2,4,4,4,4,5,                                                // Ax
    2,5,5,7,4,4,4,6,2,4,2,2,4,4,4,5,                                                // Bx
    2,6,3,4,3,3,5,6,2,2,2,3,4,4,6,5,                                                // Cx
    2,5,5,7,6,4,6,6,2,4,3,3,6,4,7,5,                                                // Dx
    2,6,3,4,3,3,5,6,2,2,2,3,4,4,6,5,                                                // Ex
    2,5,5,7,5,4,6,6,2,4,4,2,8,4,7,5,                                                // Fx
};
