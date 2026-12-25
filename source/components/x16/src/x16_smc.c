// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      x16_smc.c
//      Purpose :   The System Management Controller : the keyboard, the mouse, reset and power.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A small computer on the I2C bus. A message to it is a command, then its data. Reading gives
//      what the last command asks for, or if there was none in this message, what command $40 chose.
//      Facts : its README (sources.md). This says it is version 48.1.0.
//

#include <string.h>
#include "x16_local.h"

#define QUEUE           (16)                                                        // Key codes it holds
#define EVENTS          (256)                                                       // Waiting for room there (a power of 2)
#define RELEASED        (0x80)
#define MAX_REPLY       (8)

#define MOUSE_WHEEL     (3)                                                         // Kinds of mouse
#define MOUSE_BUTTONS   (4)

//
//      The keys' numbers (IBM's), by USB code. 0 has none. From the ROM's keycode.inc.
//
static const uint8_t keyNumbers[256] = {
    0x00,0x00,0x00,0x00,0x1F,0x32,0x30,0x21,0x13,0x22,0x23,0x24,0x18,0x25,0x26,0x27,
    0x34,0x33,0x19,0x1A,0x11,0x14,0x20,0x15,0x17,0x31,0x12,0x2F,0x16,0x2E,0x02,0x03,
    0x04,0x05,0x06,0x07,0x08,0x09,0x0A,0x0B,0x2B,0x6E,0x0F,0x10,0x3D,0x0C,0x0D,0x1B,
    0x1C,0x1D,0x1D,0x28,0x29,0x01,0x35,0x36,0x37,0x1E,0x70,0x71,0x72,0x73,0x74,0x75,
    0x76,0x77,0x78,0x79,0x7A,0x7B,0x7C,0x7D,0x7E,0x4B,0x50,0x55,0x4C,0x51,0x56,0x59,
    0x4F,0x54,0x53,0x5A,0x5F,0x64,0x69,0x6A,0x6C,0x5D,0x62,0x67,0x5C,0x61,0x66,0x5B,
    0x60,0x65,0x63,0x68,0x2D,0x41,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x41,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x38,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x3A,0x2C,0x3C,0x3B,0x40,0x39,0x3E,0x3F,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
    0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00,
};

static uint8_t events[EVENTS];                                                      // Key numbers : added by any one task
static uint32_t eventsIn = 0,eventsOut = 0;
static uint8_t queue[QUEUE];
static int queued = 0;

static uint8_t repeating;                                                           // The last key pressed, 0 if it's up
static int repeatWait,repeatDelay,repeatEvery;                                      // In cycles

static int mouseX,mouseY,mouseWheel;                                                // Moved, and not sent yet
static uint8_t mouseButtons;
static bool mouseChanged;
static uint8_t mouseID;

static uint8_t command,defaultCommand,values[4];                                    // The message : its command, and data
static int written;                                                                 // How many bytes there were
static uint8_t reply[MAX_REPLY];
static int replySize,replied;
static uint8_t keyboardStatus,echo;

void X16SMCReset(void) {
    queued = 0;repeating = 0;eventsOut = eventsIn;
    repeatDelay = 500 * X16_CLOCK_MHZ * 1000;repeatEvery = 92 * X16_CLOCK_MHZ * 1000;    // A PS/2 keyboard's
    mouseX = mouseY = mouseWheel = 0;mouseChanged = false;mouseID = MOUSE_WHEEL;
    command = 0;defaultCommand = 0x41;written = 0;replySize = replied = 0;
    keyboardStatus = 0;
}

// *******************************************************************************************
//
//                                      Keys and the mouse
//
// *******************************************************************************************

/**
 * @brief      A key has gone down or up.
 */
void X16KeyChanged(uint8_t usbCode,uint8_t modifiers,bool isDown) {
    const uint8_t number = keyNumbers[usbCode];
    const uint32_t in = eventsIn;
    if (number == 0 || in - __atomic_load_n(&eventsOut,__ATOMIC_ACQUIRE) >= EVENTS) return;
    events[in % EVENTS] = number | (isDown ? 0 : RELEASED);
    __atomic_store_n(&eventsIn,in + 1,__ATOMIC_RELEASE);
}

/**
 * @brief      Once a frame : take what keys have come, and repeat one held down.
 */
void X16SMCFrame(void) {
    while (queued < QUEUE && eventsOut != __atomic_load_n(&eventsIn,__ATOMIC_ACQUIRE)) {
        const uint8_t key = events[eventsOut % EVENTS];
        __atomic_store_n(&eventsOut,eventsOut + 1,__ATOMIC_RELEASE);
        queue[queued++] = key;
        if ((key & RELEASED) == 0) { repeating = key;repeatWait = repeatDelay; }
        else if ((key & 0x7F) == repeating) repeating = 0;
    }
    if (repeating == 0) return;
    repeatWait -= X16_FRAME_CYCLES;
    if (repeatWait > 0) return;
    if (queued < QUEUE) queue[queued++] = repeating;
    repeatWait += repeatEvery;
}

void X16MouseMoved(int dx,int dy,int wheel,uint8_t buttons) {
    mouseX += dx;mouseY += dy;mouseWheel += wheel;
    mouseButtons = buttons;mouseChanged = true;
}

static uint8_t _GetKey(void) {
    if (queued == 0) return 0;
    const uint8_t key = queue[0];
    memmove(queue,queue + 1,--queued);
    return key;
}

static int _Limit(int *value,int most) {                                            // As much as fits in a packet
    const int n = (*value > most) ? most : (*value < -most) ? -most : *value;
    *value -= n;
    return n;
}

/**
 * @brief      A PS/2 mouse's packet : it counts up the screen. One 0 if it hasn't moved.
 */
static int _GetMouse(uint8_t *p) {
    p[0] = 0;
    if (!mouseChanged) return 1;
    const int x = _Limit(&mouseX,255),y = -_Limit(&mouseY,255);
    p[0] = 0x08 | (mouseButtons & 7) | ((x < 0) ? 0x10 : 0) | ((y < 0) ? 0x20 : 0);
    p[1] = x;p[2] = y;
    const int wheel = _Limit(&mouseWheel,7);
    if (mouseID >= MOUSE_WHEEL) p[3] = -wheel;
    if (mouseID == MOUSE_BUTTONS) p[3] = (-wheel & 15) | ((mouseButtons & 0x18) << 1);
    mouseChanged = mouseX != 0 || mouseY != 0 || mouseWheel != 0;
    return (mouseID >= MOUSE_WHEEL) ? 4 : 3;
}

// *******************************************************************************************
//
//                                          The bus
//
// *******************************************************************************************

/**
 * @brief      Work out what reading gives.
 *
 * @return     false to not answer, as the quick commands do when there is nothing.
 */
static bool _MakeReply(int which) {
    replySize = 1;replied = 0;reply[0] = 0;
    switch (which) {
        case 0x07:  reply[0] = _GetKey();break;
        case 0x08:  reply[0] = echo;break;
        case 0x18:  reply[0] = keyboardStatus;break;
        case 0x1B:  reply[0] = 1;break;                                             // The keyboard is ready.
        case 0x21:  replySize = _GetMouse(reply);break;
        case 0x22:  reply[0] = mouseID;break;
        case 0x30:  reply[0] = 48;break;
        case 0x31:  reply[0] = 1;break;
        case 0x32:  reply[0] = 0;break;
        case 0x41:  if (queued == 0) return false;
                    reply[0] = _GetKey();break;
        case 0x42:  if (!mouseChanged) return false;
                    replySize = _GetMouse(reply);break;
        case 0x43:  if (queued == 0 && !mouseChanged) return false;
                    reply[0] = _GetKey();replySize = 1 + _GetMouse(reply + 1);break;
        default:    reply[0] = 0xFF;break;
    }
    return true;
}

static bool _Start(bool reading) {
    if (!reading) { written = 0;return true; }
    const int which = (command != 0) ? command : defaultCommand;
    command = 0;
    return _MakeReply(which);
}

static uint8_t _Read(void) { return (replied < replySize) ? reply[replied++] : 0; }

/**
 * @brief      A command to the keyboard : only how keys repeat does anything.
 */
static void _KeyboardCommand(int what,uint8_t value) {
    keyboardStatus = 0xFA;                                                          // It did it.
    if (what != 0xF3) return;
    repeatDelay = (((value >> 5) & 3) + 1) * 250 * X16_CLOCK_MHZ * 1000;
    repeatEvery = (8 + (value & 7)) * (1 << ((value >> 3) & 3)) * 4170 * X16_CLOCK_MHZ;
}

static void _Write(uint8_t data) {
    if (written == 0) command = data; else if (written <= 4) values[written - 1] = data;
    written++;
    if (written != ((command == 0x1A) ? 3 : 2)) return;
    switch (command) {
        case 0x01:  if (data == 0) x16.off = true; else x16.resetWanted = true;
                    X16StopCPU();break;
        case 0x02:  x16.resetWanted = true;X16StopCPU();break;
        case 0x03:  x16.nmiWanted = true;X16StopCPU();break;
        case 0x08:  echo = data;break;
        case 0x19:  _KeyboardCommand(data,0);break;
        case 0x1A:  _KeyboardCommand(values[0],data);break;
        case 0x20:  if (data == 0 || data == MOUSE_WHEEL || data == MOUSE_BUTTONS) mouseID = data;
                    break;
        case 0x40:  defaultCommand = data;break;
    }
    command = 0;                                                                    // (Done : not for reading after.)
}

static void _Stop(void) { }

const I2CDEVICE smcDevice = { 0x42,_Start,_Write,_Read,_Stop };
