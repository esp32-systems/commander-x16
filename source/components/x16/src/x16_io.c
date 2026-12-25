// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      x16_io.c
//      Purpose :   The X16's I/O, $9F00 to $9FFF : who is there, and their interrupts.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <string.h>
#include "x16_local.h"

#define VIA_1           (0x00)                                                      // In 16s
#define VIA_2           (0x01)
#define OPEN_BUS        (0x9F)                                                      // Nothing there : the address's top half

#define I2C_DATA        (0x01)                                                      // On VIA 1's port A
#define I2C_CLOCK       (0x02)
#define PAD_LATCH       (0x04)
#define PAD_CLOCK       (0x08)
#define PAD_DATA        (0x80)                                                      // The first pad's. The others' are below it.

static uint32_t padButtons[X16_PADS] = { ~0u,~0u,~0u,~0u };                         // As they are sent : 0 is pressed
static uint32_t padShift[X16_PADS] = { ~0u,~0u,~0u,~0u };                           // The next bit is at the top
static uint8_t padPins = 0;                                                         // The latch and clock as they were

/**
 * @brief      Say what is pressed.
 *
 * @param[in]  buttons  X16_PAD_ values, or -1 if there is no pad
 */
void X16SetPad(int pad,int buttons) {
    padButtons[pad] = (buttons < 0) ? ~0u : (uint32_t)(~buttons & 0xFFFF) << 16;    // (0s after 16 bits. Nothing there is 1s.)
}

/**
 * @brief      The pads' latch and clock. Each is a shift register : the latch loads it, and the clock
 *             going up moves it on.
 *
 * @return     Their data lines
 */
static uint8_t KEEPINRAM(_Pads)(uint8_t pins) {
    if (pins & PAD_LATCH) {
        for (int i = 0;i < X16_PADS;i++) padShift[i] = padButtons[i];
    } else if (pins & ~padPins & PAD_CLOCK) {
        for (int i = 0;i < X16_PADS;i++) padShift[i] = (padShift[i] << 1) | (padShift[i] & (padButtons[i] & 1));
    }
    padPins = pins;
    uint8_t data = 0;
    for (int i = 0;i < X16_PADS;i++) if (padShift[i] >> 31) data |= PAD_DATA >> i;
    return data;
}

//
//      A VIA has been read or written : an interrupt may have come or gone, or be due sooner than the
//      end of this run.
//
static void KEEPINRAM(_VIAUsed)(const VIA *v,uint64_t now,bool written) {
    X16UpdateInterrupts(now);
    if (written && (v->ier & 0x7F) != 0) X16StopCPU();
}

/**
 * @brief      VIA 1's port A : the I2C bus, and the pads.
 */
static void KEEPINRAM(_PortA)(uint64_t now) {
    const uint8_t pins = x16.via1.orA | ~x16.via1.ddrA;                             // Low only if it is an output, and 0
    X16I2CLines((pins & I2C_DATA) != 0,(pins & I2C_CLOCK) != 0);
    VIASetPortInputs(&x16.via1,VIA_PORT_A,_Pads(pins) | 0x0E | (X16I2CData() ? I2C_DATA : 0),now);
}

/**
 * @brief      Read $9Fxx.
 */
uint8_t KEEPINRAM(X16ReadIO)(uint16_t a,uint64_t now) {
    if ((a & 0xE0) == 0x20) {
        if ((a & 31) == 7) X16UpdateInterrupts(now);                                // (The FIFO may have become low.)
        x16.now = now;
        return VERARead(a & 31);
    }
    const int block = (a >> 4) & 15;
    if (block <= VIA_2) {
        VIA *v = (block == VIA_1) ? &x16.via1 : &x16.via2;
        const uint8_t data = VIARead(v,a & 15,now);
        _VIAUsed(v,now,false);
        return data;
    }
    if ((a & 0xE0) == 0x40) return (a & 1) ? X16ReadYM(now) : OPEN_BUS;             // (It is all through $9F40-$9F5F.)
    if (block == 10) return X16ReadFigures(a & 15);
    return OPEN_BUS;
}

/**
 * @brief      Write $9Fxx.
 */
void KEEPINRAM(X16WriteIO)(uint16_t a,uint8_t d,uint64_t now) {
    if ((a & 0xE0) == 0x20) {
        const int reg = a & 31;
        x16.now = now;
        VERAWrite(reg,d);
        if (reg >= 5 && reg <= 7) X16UpdateInterrupts(now);                         // CTRL (it may reset), IEN, ISR
        if (reg >= 0x1B && reg <= 0x1D && (vera.enable & VERA_INT_AUDIO)) {         // The FIFO may be low, or not now.
            const bool isData = reg == 0x1D;
            if (isData && !(vera.status & VERA_INT_AUDIO)) return;
            X16UpdateInterrupts(now);
            if (!isData || !(vera.status & VERA_INT_AUDIO)) X16StopCPU();     // (Data only once it isn't low : it can be.)
        }
        return;
    }
    const int block = (a >> 4) & 15;
    if (block <= VIA_2) {
        VIA *v = (block == VIA_1) ? &x16.via1 : &x16.via2;
        const int reg = a & 15;
        VIAWrite(v,reg,d,now);
        if (block == VIA_1 && (reg == VIA_ORA || reg == VIA_ORA_NH || reg == VIA_DDRA)) _PortA(now);
        else _VIAUsed(v,now,true);
        return;
    }
    if ((a & 0xE0) == 0x40) X16WriteYM(a & 1,d,now);
}

void KEEPINRAM(X16UpdateInterrupts)(uint64_t now) {
    vera.status = (vera.status & ~VERA_INT_AUDIO) | (X16IsFIFOLow(now) ? VERA_INT_AUDIO : 0);
    X16SetIRQ(VERAInterrupt() || VIAInterrupt(&x16.via1,now) || VIAInterrupt(&x16.via2,now));
}

/**
 * @brief      How long until a VIA's timer may interrupt.
 *
 * @return     Cycles, at least 1. A lot if one is already.
 */
uint32_t KEEPINRAM(X16NextInterrupt)(uint64_t now) {
    uint32_t next = (vera.enable & VERA_INT_AUDIO) ? X16CyclesToFIFOLow(now) : 0xFFFFFFFF;
    for (int i = 0;i < 2;i++) {
        VIA *v = i ? &x16.via2 : &x16.via1;
        if ((v->ier & 0x7F) == 0) continue;
        const uint32_t n = VIACyclesToInterrupt(v,now);
        if (n != 0 && n < next) next = n;
    }
    return next;
}

void X16IOReset(void) {
    VIAReset(&x16.via1,x16.clock);VIAReset(&x16.via2,x16.clock);
    x16.now = x16.clock;
    VERAReset();X16SoundReset();
    X16I2CReset();X16SMCReset();X16RTCReset();
    _PortA(x16.clock);
    X16UpdateInterrupts(x16.clock);
}
