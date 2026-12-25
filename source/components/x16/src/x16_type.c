// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      x16_type.c
//      Purpose :   Typing text, and starting a program, for the command line.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      It waits until BASIC says READY, then presses the keys an American keyboard has for each
//      character, one a few frames after another : BASIC only remembers ten.
//

#include <string.h>
#include <stdlib.h>
#include "x16_local.h"

#define TEXT_AT         (0x1B000)                                                   // The KERNAL's screen, in video RAM
#define TEXT_LINE       (256)
#define FRAMES_EACH     (2)                                                         // Down for so many frames, then up
#define VARTAB          (0x03E1)                                                    // BASIC's end of the program
#define SHIFT           (0xE1)
#define LINE_FRAMES     (6)                                                         // Longer, after RETURN

static char *text = NULL;                                                           // What is left is from here
static int at = 0,wait = 0;
static uint8_t held = 0;                                                            // USB code, 0 if none
static bool heldShift = false,ready = false;

static uint8_t *program = NULL;                                                     // To put in memory first
static int programSize = 0;

/**
 * @brief      Type this, once BASIC is ready. Added to what there is.
 */
void X16TypeText(const char *s) {
    const int have = (text != NULL) ? strlen(text + at) : 0;
    char *both = malloc(have + strlen(s) + 1);
    if (both == NULL) return;
    if (have != 0) memcpy(both,text + at,have);
    strcpy(both + have,s);
    free(text);
    text = both;at = 0;
}

/**
 * @brief      Put a program in memory, where its first two bytes say.
 *
 * @return     The address
 */
int X16PutProgram(const uint8_t *data,int size) {
    const int address = data[0] | (data[1] << 8);
    for (int i = 2;i < size && address + i - 2 < 0x9F00;i++) X16WriteMemory(address + i - 2,data[i]);
    return address;
}

/**
 * @brief      Put a program in memory once BASIC is ready, and perhaps run it.
 *
 * @param      data  The file, which is kept (and freed)
 */
void X16StartProgram(uint8_t *data,int size,bool run) {
    char line[20];
    const int address = data[0] | (data[1] << 8);
    free(program);
    program = data;programSize = size;
    if (address == 0x0801) strcpy(line,"RUN\n"); else snprintf(line,sizeof(line),"SYS %d\n",address);
    if (run) X16TypeText(line);
}

/**
 * @brief      Is READY. at the left of the screen ?
 */
static bool _IsReady(void) {
    static const uint8_t word[] = { 18,5,1,4,25,'.' };
    for (int y = 0;y < 60;y++) {
        int same = 0;
        while (same < 6 && vera.ram[TEXT_AT + y * TEXT_LINE + same * 2] == word[same]) same++;
        if (same == 6) return true;
    }
    return false;
}

/**
 * @brief      The key for a character.
 */
static uint8_t _KeyFor(char c,bool *shift) {
    static const char plain[] = "1234567890\n\x1B\b\t -=[]\\#;'`,./";               // From USB code $1E
    static const char shifted[] = "!@#$%^&*()\n\x1B\b\t _+{}|\x7F:\"~<>?";
    *shift = false;
    if (c >= 'a' && c <= 'z') return c - 'a' + 4;
    if (c >= 'A' && c <= 'Z') return c - 'A' + 4;                                   // (BASIC's capitals need no SHIFT.)
    if (c == '_') return 0x35;                                                      // (PETSCII's left arrow, which it is there)
    const char *p = (c != 0) ? strchr(plain,c) : NULL;
    if (p != NULL && c != '#') return p - plain + 0x1E;
    p = (c != 0) ? strchr(shifted,c) : NULL;
    if (p == NULL) return 0;
    *shift = true;
    return p - shifted + 0x1E;
}

/**
 * @brief      Once a frame : the next key.
 */
void X16TypeFrame(void) {
    if (text == NULL && program == NULL) return;
    if (wait > 0) { wait--;return; }
    if (!ready) { ready = _IsReady();wait = 5;return; }
    if (program != NULL) {
        const int address = X16PutProgram(program,programSize),end = address + programSize - 2;
        if (address == 0x0801) { X16WriteMemory(VARTAB,end);X16WriteMemory(VARTAB + 1,end >> 8); }
        free(program);program = NULL;
    }
    if (text == NULL) return;
    if (held != 0) {                                                                // Let go of the last one
        X16KeyChanged(held,0,false);
        if (heldShift) X16KeyChanged(SHIFT,0,false);
        wait = (held == 0x28) ? LINE_FRAMES : FRAMES_EACH;held = 0;
        return;
    }
    const char c = text[at];
    if (c == '\0') { free(text);text = NULL;at = 0;return; }
    at++;
    held = _KeyFor(c,&heldShift);
    if (held == 0) return;
    if (heldShift) X16KeyChanged(SHIFT,0,true);
    X16KeyChanged(held,0,true);
    wait = FRAMES_EACH;
}

void X16TypeReset(void) { ready = false;held = 0; }
