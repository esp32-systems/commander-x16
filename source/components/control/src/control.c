// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      control.c
//      Purpose :   Control of the X16 from the PC, over the serial link.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      A program on the PC (source/scripts/control.py) sends commands over the serial
//      link : on the board the USB-C port the log uses, in the runtime a TCP port (-control).
//      They are done by CTLUpdate(), between the X16's frames.
//
//      A command is a line of text : a word, then its arguments, separated by spaces. Every
//      number, and every name or data, is in hex (names and data as two digits a byte), so
//      nothing needs quoting. The reply is a line : "OK", perhaps followed by a space and
//      the answer, or "ERR" and a message.
//
//      HELLO                       Start : the log is turned off. OK X16CONTROL <version>
//      BYE                         End : the log is turned on again (also after 10s silence).
//      STATUS                      OK <paused> <frames left to run> <frame count>
//      DIR <dir>                   OK <entries> : each <D or F>:<size>:<name>, comma separated
//      READ <file> <offset> <n>    OK <data> : up to n bytes (n up to 4096) from offset
//      WRITE <file> <offset> <data>   Write into an existing file (extending it at its end)
//      ZERO <file> <offset> <n>    Write zeros, as WRITE
//      CREATE <file>               A new empty file (replacing any)
//      DELETE <file>               Delete a file, or an empty directory
//      RENAME <old> <new>
//      MKDIR <dir>
//      REGS                        OK then A X Y S P PC, the RAM and ROM banks
//      SETREG <reg> <value>        One of those
//      PEEK <address> <n>          OK <data> : up to 4096 bytes, as the CPU sees them now, with no side effects
//      POKE <address> <data>
//      BANK <bank> <offset> <n>    OK <data> : a RAM bank, or a ROM one with 100 added
//      BPOKE <bank> <offset> <data>   Change it (the ROM's own, until the next start)
//      VRAM <address> <n>          OK <data> : up to 4096 bytes of video RAM
//      VPOKE <address> <data>
//      NMI                         Press the NMI button
//      RESET <hard>                1 as if turned off and on, 0 as the reset button
//      DISK [S|C|N <name> [MB]]    OK <S|C> <name> : what device 8 is. S a directory of the storage, C an
//                                  SD card image, N a new image. Reset after changing it
//      CART [name]                 OK <name> : the cartridge, - to take it out. Reset after changing it
//      PAUSE, RESUME               Stop and start the X16
//      RUN <frames>                Run that many frames, then pause
//      C816 [0|1]                  OK <n> : a 65C816, once it is reset, or not
//      SPEED [n]                   OK <n> : times real speed, 0 flat out
//      KEYS <modifiers> [codes]    Hold these USB keys (hex pairs, 6 at most), until the next KEYS
//      NETWORK [<in>]              OK <state> <address> : 0 off, 1 broken, 2 no cable, 3 no address,
//                                  4 ready. <in> 0 pretends that the cable is out, 1 in
//      REPORT <type> <id> <data>   Pretend that a USB device sent this : D (its descriptor), G
//                                  (a pad), U (unplugged) or M (mouse). id is its VID and PID
//      STATS                       OK <us> <cycles> <us busy> <frames> <drawn> <free memory>
//      SOUND                       OK <data> : the last 10ms played, 16 bit samples, left, right
//      TASKS                       OK <name>:<core>:<us>, ... since the last TASKS (the board)
//      LINE <y>                    OK <count><colour>... : a line of the display (720), count 3
//                                  digits, colour 6 (red, green, blue) ; or = as the one above
//

#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include "control_module.h"
#include "x16_module.h"
#include "vera_module.h"
#include "network_module.h"
#include "keyboard_module.h"
#include "sound_module.h"
#include "cpu65c02.h"
#include "storage_module.h"
#include "display_module.h"

#define VERSION         (1)
#define MAX_REPORT      (512)                                                       // and a USB report
#define MAX_DATA        (4096)                                                      // Bytes a command or reply carries
#define LINE_SIZE       (DSP_WIDTH * 9 + 64)                                        // (A LINE, with every pixel different)
#define TIMEOUT_MS      (10000)                                                     // Silence : the log comes back.
#define TIME_SLICE_MS   (20)                                                        // Longest CTLUpdate() runs for

static char *command = NULL;                                                        // The line coming in
static int commandLength = 0;
static char *reply;                                                                  // The line going out
static uint8_t *data;                                                               // (These are malloced : in PSRAM on the board.)
static bool connected = false;
static uint32_t lastCommand;

// *******************************************************************************************
//
//                                      Arguments
//
// *******************************************************************************************

static char *arguments[4];
static int argumentCount;

static bool waiting = false;                                                        // For the ROMs : there is no machine
#include "control_shared.h"

// *******************************************************************************************
//
//                                      X16 commands
//
// *******************************************************************************************

static void _Registers(void) {
    X16GetRegisters();
    const uint8_t values[] = { c02.a,c02.x,c02.y,c02.s,c02.p };
    _Reply("OK");
    for (int i = 0;i < 5;i++) _AddText(" %02X",values[i]);
    _AddText(" %04X",c02.pc);_AddText(" %02X",X16ReadMemory(0));_AddText(" %02X",X16ReadMemory(1));
}

static void _SetRegister(void) {
    static const struct { const char *name;uint8_t *value; } bytes[] = {
        { "A",&c02.a },{ "X",&c02.x },{ "Y",&c02.y },{ "S",&c02.s },{ "P",&c02.p },{ NULL,NULL }
    };
    uint32_t value;
    if (argumentCount < 3 || !_Number(2,&value)) { _Error("arguments",0);return; }
    char *r = arguments[1];
    for (char *p = r;*p != '\0';p++) *p = toupper(*p);
    bool found = false;
    X16GetRegisters();
    for (int i = 0;bytes[i].name != NULL;i++) if (strcmp(r,bytes[i].name) == 0) { *bytes[i].value = value;found = true; }
    if (strcmp(r,"PC") == 0) { c02.pc = value;c02.waiting = c02.stopped = false;found = true; }
    X16PutRegisters();
    if (strcmp(r,"RAM") == 0) { X16WriteMemory(0,value);found = true; }
    if (strcmp(r,"ROM") == 0) { X16WriteMemory(1,value);found = true; }
    if (found) _Reply("OK"); else _Error("register",0);
}

static void _Peek(void) {
    uint32_t address,count;
    if (!_Number(1,&address) || !_Number(2,&count) || count > MAX_DATA) { _Error("arguments",0);return; }
    for (uint32_t i = 0;i < count;i++) data[i] = X16ReadMemory(address + i);
    _Reply("OK ");
    _AddHex(data,count);
}

static void _Poke(void) {
    uint32_t address;
    int count = _Bytes(2,data,MAX_DATA);
    if (!_Number(1,&address) || count < 0) { _Error("arguments",0);return; }
    for (int i = 0;i < count;i++) X16WriteMemory(address + i,data[i]);
    _Reply("OK");
}

static void _Bank(void) {                                                           // Some of a RAM or ROM bank
    uint32_t bank,offset,count;
    if (!_Number(1,&bank) || !_Number(2,&offset) || !_Number(3,&count) || bank > 0x1FF ||
        count > MAX_DATA) { _Error("arguments",0);return; }
    for (uint32_t i = 0;i < count;i++) data[i] = X16ReadBank(bank,offset + i);
    _Reply("OK ");
    _AddHex(data,count);
}

static void _BankPoke(void) {
    uint32_t bank,offset;
    int count = _Bytes(3,data,MAX_DATA);
    if (!_Number(1,&bank) || !_Number(2,&offset) || count < 0 || bank > 0x1FF) { _Error("arguments",0);return; }
    for (int i = 0;i < count;i++) X16WriteBank(bank,offset + i,data[i]);
    _Reply("OK");
}

static void _VideoRAM(void) {
    uint32_t address,count;
    if (!_Number(1,&address) || !_Number(2,&count) || count > MAX_DATA) { _Error("arguments",0);return; }
    for (uint32_t i = 0;i < count;i++) data[i] = VERAPeek(address + i);
    _Reply("OK ");
    _AddHex(data,count);
}

static void _VideoPoke(void) {
    uint32_t address;
    int count = _Bytes(2,data,MAX_DATA);
    if (!_Number(1,&address) || count < 0) { _Error("arguments",0);return; }
    for (int i = 0;i < count;i++) VERAPoke(address + i,data[i]);
    _Reply("OK");
}

static void _C816(void) {
    uint32_t n;
    if (argumentCount > 1 && _Number(1,&n)) X16SetC816(n != 0);
    _Reply("OK");_AddText(" %X",X16GetC816());
}

static void _Speed(void) {
    uint32_t n;
    if (argumentCount > 1) {
        if (!_Number(1,&n) || n > X16_MAX_SPEED) { _Error("arguments",0);return; }
        X16SetSpeed(n);
    }
    _Reply("OK");_AddText(" %X",X16GetSpeed());
}

static void _Run(void) {
    uint32_t frames;
    if (!_Number(1,&frames)) { _Error("arguments",0);return; }
    X16RunFrames(frames);
    X16DrawNextFrame();                                                              // (So a picture is of now.)
    _Reply("OK");
}

static void _Reset(void) {
    uint32_t hard = 0;
    _Number(1,&hard);
    X16Reset(hard != 0);
    _Reply("OK");
}

static void _Disk(void) {
    char name[FS_MAXFILENAMESIZE+1];
    uint32_t size;
    if (argumentCount > 1) {
        const char kind = arguments[1][0];
        if (argumentCount < 3) name[0] = '\0'; else if (!_Name(2,name)) { _Error("name",0);return; }
        if (kind == 'S') { X16EjectCard();X16SetSharedDirectory(name);X16SetShared(true); }
        else {
            const int32_t e = (kind != 'N') ? 0 : _Number(3,&size) ? X16NewCard(name,size) : FSERR_SYSTEM;
            if (e < 0) { _Error("new",e);return; }
            if (!X16InsertCard(name)) { _Error("open",0);return; }
            X16SetShared(false);
        }
    }
    const char *now = X16IsShared() ? X16GetSharedDirectory() : X16GetCard();
    _Reply(X16IsShared() ? "OK S " : "OK C ");
    _AddHex((const uint8_t *)now,strlen(now));
}

static void _Cartridge(void) {
    char name[FS_MAXFILENAMESIZE+1];
    if (argumentCount > 1) {
        if (arguments[1][0] == '-') X16RemoveCartridge();
        else if (!_Name(1,name) || !X16InsertCartridge(name)) { _Error("open",0);return; }
    }
    _Reply("OK ");
    _AddHex((const uint8_t *)X16GetCartridge(),strlen(X16GetCartridge()));
}

static void _Statistics(void) {
    const X16STATISTICS *s = X16GetStatistics();
    snprintf(reply,LINE_SIZE,"OK %llX %llX %llX %X %X %X",(unsigned long long)COMClockMicroseconds(),
             (unsigned long long)s->cycles,(unsigned long long)s->busy,(unsigned)s->frames,(unsigned)s->drawn,
             (unsigned)COMGetFreeSystemMemory());
}

// *******************************************************************************************
//
//                                      Commands
//
// *******************************************************************************************

static void _Execute(void) {
    argumentCount = 0;                                                              // Split into words.
    char *p = command;
    while (*p != '\0' && argumentCount < 4) {
        while (*p == ' ') p++;
        if (*p == '\0') break;
        arguments[argumentCount++] = p;
        while (*p != ' ' && *p != '\0') p++;
        if (*p == ' ') *p++ = '\0';
    }
    if (argumentCount == 0) return;                                                 // (Blank : no reply.)
    char *word = arguments[0];
    for (char *q = word;*q != '\0';q++) *q = toupper(*q);
    if (strcmp(word,"HELLO") == 0) {
        connected = true;COMSetLogging(false);
        snprintf(reply,LINE_SIZE,"OK X16CONTROL %d",VERSION);
    } else if (!connected) {                                                        // Anything else first : ignored.
        return;
    } else if (waiting && strcmp(word,"STATUS") == 0) { _Reply("OK 1 0 0");                 // Paused
    } else if (waiting && !_IsForFiles(word)) { _Error("it is waiting for its ROMs",0);
    } else if (strcmp(word,"BYE") == 0) { _Reply("OK"); }
    else if (strcmp(word,"STATUS") == 0) { _Reply("OK");_AddText(" %d",X16IsPaused());_AddText(" %X",X16FramesLeft());_AddText(" %X",X16GetFrameCount()); }
    else if (strcmp(word,"REGS") == 0) _Registers();
    else if (strcmp(word,"SETREG") == 0) _SetRegister();
    else if (strcmp(word,"PEEK") == 0) _Peek();
    else if (strcmp(word,"POKE") == 0) _Poke();
    else if (strcmp(word,"BANK") == 0) _Bank();
    else if (strcmp(word,"BPOKE") == 0) _BankPoke();
    else if (strcmp(word,"VRAM") == 0) _VideoRAM();
    else if (strcmp(word,"VPOKE") == 0) _VideoPoke();
    else if (strcmp(word,"NMI") == 0) { X16PressNMI();_Reply("OK"); }
    else if (strcmp(word,"RESET") == 0) _Reset();
    else if (strcmp(word,"DISK") == 0) _Disk();
    else if (strcmp(word,"CART") == 0) _Cartridge();
    else if (strcmp(word,"PAUSE") == 0) { X16Pause(true);X16DrawNextFrame();_Reply("OK"); }
    else if (strcmp(word,"RESUME") == 0) { X16Pause(false);_Reply("OK"); }
    else if (strcmp(word,"RUN") == 0) _Run();
    else if (strcmp(word,"C816") == 0) _C816();
    else if (strcmp(word,"SPEED") == 0) _Speed();
    else if (strcmp(word,"STATS") == 0) _Statistics();
    else if (_SharedCommand(word)) { }
    else _Error("unknown command",0);
    strcat(reply,"\n");
    COMSerialWriteBlock((const uint8_t *)reply,strlen(reply));
    if (strcmp(word,"BYE") == 0) { connected = false;COMSetLogging(true); }
}

/**
 * @brief      Do any commands that have come in, for up to 20ms.
 */
void CTLUpdate(void) {
    uint32_t start = COMClock();
    int c;
    if (command == NULL) {
        char *lines = malloc(LINE_SIZE * 2 + MAX_DATA);
        if (lines == NULL) return;
        command = lines;reply = lines + LINE_SIZE;data = (uint8_t *)(lines + LINE_SIZE * 2);
    }
    while (COMClock() - start < TIME_SLICE_MS && (c = COMSerialRead()) >= 0) {
        if (c == '\n' || c == '\r') {
            command[commandLength] = '\0';
            if (commandLength > 0) {
                _Execute();
                lastCommand = COMClock();                                           // (Afterwards, as some take a while.)
            }
            commandLength = 0;
        } else if (commandLength < LINE_SIZE - 1) {
            command[commandLength++] = c;
        }
    }
    if (connected && COMClock() - lastCommand > TIMEOUT_MS) {                       // Gone quiet : the log back.
        connected = false;COMSetLogging(true);
    }
}
