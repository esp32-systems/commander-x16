// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      x16_rtc.c
//      Purpose :   The clock, an MCP7940N, and its 64 bytes of memory.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Registers 0 to 6 are the time, in BCD, and $20 to $5F memory that a battery keeps. The time is
//      the real one, and a difference if a program has set it.
//

#include <time.h>
#include <string.h>
#include "x16_local.h"
#include "storage_module.h"
#ifdef _WIN32
#define localtime_r(from,to) localtime_s(to,from)                                   // (The other way round.)
#endif

#define TIME_REGISTERS  (7)                                                         // Seconds to years
#define MEMORY          (0x20)
#define REGISTERS       (0x60)
#define RUNNING         (0x80)                                                      // In the seconds
#define OSCILLATOR      (0x20)                                                      // In the day : it is running
#define EARLIEST        (1767225600)                                                // 1st January 2026, if nothing knows

#ifdef RUNTIME
#define MEMORY_FILE     "/x16nvram.bin"
#else
#define MEMORY_FILE     "/commander-x16/x16nvram.bin"                               // The rest of the card is for other things.
#endif
#define SAVE_FRAMES     (30)                                                        // After the last write

static int saveIn = 0;
static uint8_t registers[REGISTERS] = { [0] = RUNNING };
static int which = 0;
static bool addressed = false,timeSet = false;
static int64_t difference = 0;                                                      // Between it and the real time

static uint8_t _BCD(int n) { return ((n / 10) << 4) | (n % 10); }
static int _Binary(int n) { return (n >> 4) * 10 + (n & 15); }

static time_t _RealTime(void) {
    const time_t now = time(NULL);
    return (now < EARLIEST) ? now + EARLIEST : now;
}

/**
 * @brief      Put the time in the registers. It doesn't move if it is stopped.
 */
static void _ReadTime(void) {
    if ((registers[0] & RUNNING) == 0) return;
    const time_t now = _RealTime() + difference;
    struct tm t;
    localtime_r(&now,&t);
    registers[0] = RUNNING | _BCD(t.tm_sec > 59 ? 59 : t.tm_sec);registers[1] = _BCD(t.tm_min);
    if (registers[2] & 0x40) registers[2] = 0x40 | (t.tm_hour >= 12 ? 0x20 : 0) | _BCD((t.tm_hour + 11) % 12 + 1);
    else registers[2] = _BCD(t.tm_hour);
    const int year = t.tm_year % 100;
    registers[3] = (registers[3] & 0x18) | OSCILLATOR | (t.tm_wday + 1);registers[4] = _BCD(t.tm_mday);
    registers[5] = _BCD(t.tm_mon + 1) | ((year % 4 == 0) ? 0x20 : 0);registers[6] = _BCD(year);
}

/**
 * @brief      A program has set the time : work out the difference.
 */
static void _SetTime(void) {
    struct tm t;
    memset(&t,0,sizeof(t));
    const int h = registers[2];
    t.tm_sec = _Binary(registers[0] & 0x7F);t.tm_min = _Binary(registers[1] & 0x7F);
    t.tm_hour = (h & 0x40) ? _Binary(h & 0x1F) % 12 + ((h & 0x20) ? 12 : 0) : _Binary(h & 0x3F);
    t.tm_mday = _Binary(registers[4] & 0x3F);t.tm_mon = _Binary(registers[5] & 0x1F) - 1;
    t.tm_year = 100 + _Binary(registers[6]);t.tm_isdst = -1;
    const time_t wanted = mktime(&t);
    if (wanted != (time_t)-1) difference = (int64_t)wanted - _RealTime();
}

void X16RTCReset(void) { addressed = false; }

/**
 * @brief      Its memory has a battery : here it is in a file.
 */
void X16RTCLoad(void) {
    int32_t file = FSOpenMode(MEMORY_FILE,FSMODE_READ);
    if (file < 0) return;
    FSRead(file,registers + MEMORY,REGISTERS - MEMORY);
    FSClose(file);
}

void X16RTCFrame(void) {
    if (saveIn == 0 || --saveIn != 0) return;
    int32_t file = FSOpenMode(MEMORY_FILE,FSMODE_READ | FSMODE_WRITE | FSMODE_CREATE);
    if (file < 0) return;
    FSWrite(file,registers + MEMORY,REGISTERS - MEMORY);
    FSClose(file);
}

static bool _Start(bool reading) {
    if (!timeSet) _ReadTime();
    if (!reading) addressed = false;
    return true;
}

static void _Next(void) {                                                           // The time, and the memory, each go round
    which++;
    if (which == MEMORY) which = 0;
    if (which == REGISTERS) which = MEMORY;
}

static void _Write(uint8_t data) {
    if (!addressed) { which = data % REGISTERS;addressed = true;return; }
    if (which < TIME_REGISTERS) {
        timeSet = true;
        if (which == 3) data = (data & 0x1F) | (registers[3] & OSCILLATOR);
    }
    if (which >= MEMORY && registers[which] != data) saveIn = SAVE_FRAMES;
    registers[which] = data;
    _Next();
}

static uint8_t _Read(void) {
    const uint8_t data = registers[which];
    _Next();
    return data;
}

static void _Stop(void) {
    if (!timeSet) return;
    timeSet = false;
    if (registers[0] & RUNNING) { registers[3] |= OSCILLATOR;_SetTime(); }          // Set while stopped, then started
    else registers[3] &= ~OSCILLATOR;
}

const I2CDEVICE rtcDevice = { 0x6F,_Start,_Write,_Read,_Stop };
