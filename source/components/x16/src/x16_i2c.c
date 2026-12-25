// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      x16_i2c.c
//      Purpose :   The I2C bus : the ROM drives its two wires itself, a bit at a time.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Data changes while the clock is low. While it is high, data falling is a start, and rising a
//      stop. After a start comes an address, with 1 at the bottom to read, then bytes. After each
//      is a ninth bit, from whoever received it : 0 if it was taken.
//

#include "x16_local.h"

static const I2CDEVICE *const devices[] = { &smcDevice,&rtcDevice };

static bool data = true,clock = true;                                               // The VIA's
static bool held = false;                                                           // We hold the data line low
static const I2CDEVICE *device = NULL;                                              // Being talked to
static enum { IDLE,ADDRESS,WRITING,READING } state = IDLE;
static int bits = 0;                                                                // Of this byte that have been clocked
static uint8_t shift = 0;
static bool answered = false;                                                       // The ninth bit is ours, not the VIA's.

void X16I2CReset(void) {
    if (device != NULL) device->stop();
    data = clock = true;held = false;device = NULL;state = IDLE;bits = 0;
}

bool X16I2CData(void) { return !held; }

/**
 * @brief      A byte has come.
 *
 * @return     true if it was taken.
 */
static bool _Received(void) {
    if (state == WRITING) { device->write(shift);return true; }
    device = NULL;
    for (int i = 0;i < 2;i++) if (devices[i]->address == shift >> 1) device = devices[i];
    if (device == NULL || !device->start((shift & 1) != 0)) { device = NULL;state = IDLE;return false; }
    state = (shift & 1) ? READING : WRITING;
    return true;
}

/**
 * @brief      The clock has gone up : data is looked at.
 */
static void _Up(void) {
    if (bits < 8 && state != READING) shift = (shift << 1) | (data ? 1 : 0);
    if (bits == 8 && !answered && data) state = IDLE;                               // It doesn't want another.
    bits++;
}

/**
 * @brief      The clock has gone down : data can change.
 */
static void _Down(void) {
    held = false;
    if (bits == 8) {
        answered = state != READING;
        if (answered) held = _Received();
        return;
    }
    if (bits == 9) {
        bits = 0;
        if (state == READING) shift = device->read();
    }
    if (state == READING) held = ((shift << bits) & 0x80) == 0;
}

/**
 * @brief      The VIA's side of the wires may have changed.
 */
void X16I2CLines(bool newData,bool newClock) {
    if (newClock != clock) {
        data = newData;clock = newClock;
        if (state == IDLE) { held = false;return; }
        if (clock) _Up(); else _Down();
        return;
    }
    if (newData == data) return;
    data = newData;
    if (!clock) return;
    if (device != NULL) { device->stop();device = NULL; }                           // A start, or a stop
    held = false;bits = 0;
    state = data ? IDLE : ADDRESS;
}
