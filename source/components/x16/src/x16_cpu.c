// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      x16_cpu.c
//      Purpose :   Which CPU it has, a 65C02 or a 65C816, and what the rest needs of either.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      It is chosen when the machine is reset. The shared directory, control.py and the tests use the
//      65C02's registers, c02. With a 65C816 those are copied from its own first, and back afterwards.
//

#include "x16_local.h"
#include "cpu65816.h"

static bool wanted = false;                                                         // A 65C816, from the next reset

void X16SetC816(bool on) { wanted = on; }
bool X16GetC816(void) { return wanted; }
bool X16IsC816(void) { return x16.c816; }

void X16CPUReset(void) {
    x16.c816 = wanted;
    if (x16.c816) C816Reset(); else { c816.stopped = false;C02Reset(); }
}

void KEEPINRAM(X16SetIRQ)(bool on) { if (__builtin_expect(x16.c816,0)) C816SetIRQ(on); else C02SetIRQ(on); }
void KEEPINRAM(X16StopCPU)(void) { if (x16.c816) C816StopExecution(); else C02StopExecution(); }
void X16CPUNMI(void) { if (x16.c816) C816NMI(); else C02NMI(); }

bool X16IsStopped(void) { return x16.c816 ? c816.stopped : c02.stopped; }

/**
 * @brief      Make c02 the registers of whichever it has.
 */
void X16GetRegisters(void) {
    if (!x16.c816) return;
    c02.a = c816.a;c02.x = c816.x;c02.y = c816.y;c02.s = c816.s;
    c02.p = c816.p;c02.pc = c816.pc;
    c02.stopped = c816.stopped;c02.waiting = c816.waiting;
}

/**
 * @brief      They have been changed. B, and the top half of the stack's address, stay as they were.
 */
void X16PutRegisters(void) {
    if (!x16.c816) return;
    c816.a = (c816.a & 0xFF00) | c02.a;
    if ((uint8_t)c816.x != c02.x) c816.x = c02.x;
    if ((uint8_t)c816.y != c02.y) c816.y = c02.y;
    c816.s = (c816.s & 0xFF00) | c02.s;
    c816.p = c02.p | (c816.e ? C816_P_M | C816_P_X : 0);
    c816.pc = c02.pc;
    c816.stopped = c02.stopped;c816.waiting = c02.waiting;
}
