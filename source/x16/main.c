// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   The Commander X16.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Runs the X16 in real time. Print Screen opens its menu, Ctrl and Escape reset it, Ctrl and F12 are
//      turbo, and Scroll Lock stops it, in the debugger (the runtime's -debug starts it stopped).
//
//      In the runtime, these options can be given too (help.txt) :
//
//          -speed <n>          Run at n times the speed, 1-16 ; 0 is flat out
//          -frames <n>         Run for n frames, then close
//          -shared <dir>       Device 8 is this directory of the storage, not all of it
//          -sdcard <image>     An SD card, on the storage. Device 8 is then it, and not the storage's files
//          -newsdcard <image> <MB>  Make an empty one, and use it
//          -cart <file>        A cartridge, on the storage : a .crt, or banks from 32
//          -screenshot <file>  Save the display (a PPM file on the PC) when it closes
//          -wav <file>         Record the sound (on the PC) instead of playing it : exact at any speed
//          -rom <file>         Another ROM (a file on the PC)
//          -ram <K>            How much banked RAM, 512 or 2048
//          -prg <file>         Put a program (on the PC) in memory once BASIC is ready : its first two
//                              bytes are the address
//          -run                and run it : RUN, or SYS if it isn't at $0801
//          -load <file>        The same as -prg and -run
//          -test <file>        Put a program (on the PC) in memory before anything runs, and start it
//                              instead of the ROM. It ends with STP, or RTS
//          -testnumber <n>     Put this in $30 first, to say which test
//          -c816               Have a 65C816, not a 65C02
//          -type <text>        Type this once BASIC is ready. \n is RETURN
//          -dump <file>        Save memory, all 64K as the CPU sees it, then video RAM, when it closes
//

#include "x16.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif
#include "vera_module.h"
#include "cpu65c02.h"
#include "input.h"
#include "menu.h"
#include "debug.h"
#include <string.h>
#include <stdlib.h>
#ifdef CPU_DEBUGGER
#include "c02_debugger.h"
#endif

#define FLAT_OUT_US     (14000)

static int speed = -1;                                                              // -speed
static uint32_t framesWanted = 0;                                                   // -frames, 0 for no limit
static const char *pictureFile = NULL;                                              // -screenshot
static const char *cardFile = NULL;                                                 // -sdcard, -newsdcard
static const char *romFile = NULL,*testFile = NULL,*dumpFile = NULL;                // -rom, -test, -dump
static const char *programFile = NULL,*typeText = NULL;                             // -prg, -type
static int testNumber = 0;                                                          // -testnumber
static bool runProgram = false;                                                     // -run

static ROMFILE rom[] = { { "rom.bin",0x40000 },{ NULL } };                          // The ROM

/**
 * @brief      Read the command line (the runtime's ; the board has none).
 */
static void _Options(void) {
    for (int i = 0;i < COMArgumentCount();i++) {
        char *option = COMArgument(i),*value = COMArgument(i + 1);
        if (strcmp(option,"-run") == 0) runProgram = true;
        if (strcmp(option,"-c816") == 0) X16SetC816(true);
        #ifdef CPU_DEBUGGER
        if (strcmp(option,"-debug") == 0) DBGStartStopped();
        #endif
        if (value == NULL) continue;
        if (strcmp(option,"-speed") == 0) speed = atoi(value);
        if (strcmp(option,"-frames") == 0) framesWanted = atoi(value);
        if (strcmp(option,"-screenshot") == 0) pictureFile = value;
        if (strcmp(option,"-rom") == 0) romFile = value;
        if (strcmp(option,"-ram") == 0) X16SetMemory(atoi(value) / 8);
        if (strcmp(option,"-cart") == 0 && !X16InsertCartridge(value)) LOG("Can't read %s",value);
        if (strcmp(option,"-sdcard") == 0) cardFile = value;
        if (strcmp(option,"-shared") == 0) { X16SetSharedDirectory(value);X16SetShared(true); }
        if (strcmp(option,"-newsdcard") == 0 && COMArgument(i + 2) != NULL) {
            const int error = X16NewCard(value,atoi(COMArgument(i + 2)));
            if (error != 0) LOG("Can't make %s (%d)",value,error); else cardFile = value;
        }
        if (strcmp(option,"-test") == 0) testFile = value;
        if (strcmp(option,"-testnumber") == 0) testNumber = atoi(value);
        if (strcmp(option,"-prg") == 0) programFile = value;
        if (strcmp(option,"-load") == 0) { programFile = value;runProgram = true; }
        if (strcmp(option,"-type") == 0) typeText = value;
        if (strcmp(option,"-dump") == 0) dumpFile = value;
        if (strcmp(option,"-wav") == 0 && !X16StartRecording(value)) LOG("Can't write %s",value);
    }
}

/**
 * @brief      Save the display, for -screenshot : a PPM file, red, green and blue bytes (the
 *             frame buffer is blue, green, red).
 *
 * @return     false if it can't be.
 */
static bool _SavePicture(void) {
    FILE *f = fopen(pictureFile,"wb");
    if (f == NULL) { LOG("Can't write %s",pictureFile);return false; }
    X16DrawNextFrame();                                                              // (It may not have been drawn.)
    X16RunFrame(true);
    fprintf(f,"P6\n%d %d\n255\n",DSP_WIDTH,DSP_HEIGHT);
    const uint8_t *p = DSPGetFrameBuffer();
    for (int i = 0;i < DSP_WIDTH * DSP_HEIGHT;i++,p += 3) { fputc(p[2],f);fputc(p[1],f);fputc(p[0],f); }
    return fclose(f) == 0;
}

/**
 * @brief      Read a file of the PC's.
 *
 * @return     It, to be freed, or NULL
 */
static uint8_t *_ReadFile(const char *name,int most,int *size) {
    FILE *f = fopen(name,"rb");
    if (f == NULL) { LOG("Can't read %s",name);return NULL; }
    uint8_t *data = malloc(most);
    *size = (data == NULL) ? 0 : fread(data,1,most,f);
    fclose(f);
    return data;
}

/**
 * @brief      Type -type's text, in which \\n is RETURN.
 */
static void _Type(void) {
    char *text = strdup(typeText),*to = text;
    for (const char *p = typeText;*p != '\0';p++) {
        if (p[0] == '\\' && p[1] == 'n') { *to++ = '\n';p++; } else *to++ = *p;
    }
    *to = '\0';
    X16TypeText(text);
    free(text);
}

/**
 * @brief      Start -test's program.
 *
 * @return     false if it can't be read.
 */
static bool _StartTest(void) {
    int size;
    uint8_t *data = _ReadFile(testFile,0x10002,&size);
    if (data == NULL || size < 3) { free(data);return false; }
    X16GetRegisters();
    c02.pc = X16PutProgram(data,size);c02.s = 0xFD;                                 // RTS goes to an STP.
    X16WriteMemory(0x01FE,0xFF);X16WriteMemory(0x01FF,0x02);X16WriteMemory(0x0300,0xDB);
    X16WriteMemory(0x0030,testNumber);
    X16PutRegisters();
    free(data);
    return true;
}

/**
 * @brief      Save memory, for -dump.
 *
 * @return     false if it can't be.
 */
static bool _SaveMemory(void) {
    FILE *f = fopen(dumpFile,"wb");
    if (f == NULL) { LOG("Can't write %s",dumpFile);return false; }
    for (int a = 0;a < 0x10000;a++) fputc(X16ReadMemory(a),f);
    for (int a = 0;a < VERA_RAM_SIZE;a++) fputc(VERAPeek(a),f);
    return fclose(f) == 0;
}

/**
 * @brief      The ROM, from the storage, or -rom's.
 */
static bool _LoadROM(void) {
    if (romFile == NULL) {
        CTLSetWaiting(true);
        if (!ROMLoad("commander-x16",rom,CTLUpdate)) return false;
        X16LoadROM(rom[0].data,rom[0].size);ROMFree(&rom[0]);
        CTLSetWaiting(false);
        return true;
    }
    int size;
    uint8_t *data = _ReadFile(romFile,X16_ROM_BANKS * 16384,&size);
    if (data == NULL) return false;
    X16LoadROM(data,size);free(data);
    return true;
}

/**
 * @brief      Run the X16.
 *
 * @return     Never returns on the board.
 */
int MAINPROGRAM(void) {
    DSPInitialise();
    HIDInitialise();
    SNDInitialise();
    STGInitialise();
    NETInitialise();
    if (!X16Initialise()) {
        LOG("Not enough memory");
        #ifndef RUNTIME
        LOG("Internal : %d free, %d in one piece",(int)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                                                  (int)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
        #endif
        return 1;
    }
    X16SetShared(true);
    INPInitialise();
    DEBInitialise();
    SETSetVolume(SETGetVolume());
    SETLoad();
    _Options();
    if (!_LoadROM()) return 1;
    if (cardFile != NULL) {
        if (!X16InsertCard(cardFile)) { LOG("Can't read %s",cardFile);return 1; }
        X16SetShared(false);
    }
    X16Reset(true);
    #ifdef CPU_DEBUGGER
    DBGSetIdle(CTLUpdate);                                                          // Commands work in the debugger too.
    #endif
    if (speed >= 0) X16SetSpeed(speed);
    if (testFile != NULL && !_StartTest()) return 1;
    if (programFile != NULL) {
        int size;
        uint8_t *data = _ReadFile(programFile,0x10002,&size);
        if (data == NULL || size < 3) return 1;
        X16StartProgram(data,size,runProgram);
    }
    if (typeText != NULL) _Type();
    LOG("Commander X16 started");
    while (COMAppRunning()) {
        CTLUpdate();                                                                // Commands from the PC
        if (MENUpdate()) { COMUpdate();continue; }
        bool enough = false;
        const uint64_t start = COMClockMicroseconds();
        while (X16Update()) {                                                       // Flat out, COMUpdate() waits for the
            enough = framesWanted != 0 && X16GetFrameCount() >= framesWanted;       // display on the PC : do many first.
            if (enough || X16GetSpeed() != 0 || X16IsOff() || X16IsStopped() ||
                COMClockMicroseconds() - start >= FLAT_OUT_US) break;
        }
        if (enough) break;
        INPUpdate();
        if (INPResetWanted()) X16Reset(true);
        if (INPTurboWanted()) X16SetSpeed(X16GetSpeed() == 1 ? 0 : 1);
        if (testFile != NULL && X16IsStopped()) break;
        #ifdef RUNTIME
        if (X16IsOff()) {                                                           // POWEROFF closes it.
            X16DrawNextFrame();X16SetSpeed(0);X16Update();                          // (What it last did may not have been drawn.)
            break;
        }
        #endif
        COMUpdate();
    }
    if (pictureFile != NULL && !_SavePicture()) return 1;
    if (dumpFile != NULL && !_SaveMemory()) return 1;
    X16Close();
    return 0;
}
