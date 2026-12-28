// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      settings.c
//      Purpose :   The settings, and keeping them in a file on the storage.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The file is x16.cfg : a line for each, its name and value. A line that isn't known, or a value that
//      can't be, is ignored. It is written when the menu closes, if something was changed. The command
//      line's options are used after it is read. (From the Spectrum Next emulator's next_settings.c.)
//

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "menu.h"
#include "input.h"
#include "x16_module.h"
#include "network_module.h"
#include "sound_module.h"
#include "storage_module.h"

#ifdef RUNTIME
#define FILE_NAME       "/x16.cfg"
#else
#define FILE_NAME       "/commander-x16/x16.cfg"                                              // The rest of the card is for other things.
#endif
#define FILE_SIZE       (1024)                                                      // The most that is read
#define USUAL_VOLUME    (70)

static int volume = USUAL_VOLUME;

int SETGetVolume(void) { return volume; }
void SETSetVolume(int percent) { volume = percent;SNDSetVolume(percent); }

static int _GetSpeed(void) { return X16GetSpeed() == 0; }
static void _SetSpeed(int n) { X16SetSpeed(n ? 0 : 1); }
static int _GetC816(void) { return X16GetC816(); }
static void _SetC816(int n) { X16SetC816(n != 0); }
static int _GetMemory(void) { return X16GetMemory() * 8; }
static void _SetMemory(int n) { if (n == 512 || n == 2048) X16SetMemory(n / 8); }
static int _GetScaled(void) { return X16IsScaled(); }
static void _SetScaled(int n) { X16SetScaled(n != 0); }
static int _GetNetwork(void) { return NETIsOn(); }
static void _SetNetwork(int n) { NETSetOn(n != 0); }

static const struct {
    const char *name;
    int low,high;                                                                   // What it can be
    int (*get)(void);
    void (*set)(int value);
} settings[] = {
    { "flatout",0,1,_GetSpeed,_SetSpeed },
    { "c816",0,1,_GetC816,_SetC816 },                                               // A 65C816, not a 65C02
    { "memory",512,2048,_GetMemory,_SetMemory },                                    // Banked RAM, in K
    { "volume",0,100,SETGetVolume,SETSetVolume },
    { "scaled",0,1,_GetScaled,_SetScaled },
    { "firstpad",0,X16_PADS - 1,INPGetFirstPad,INPSetFirstPad },                    // Which is player 1
    { "network",0,1,_GetNetwork,_SetNetwork },                                      // On
    { "zone",0,NET_ZONES - 1,NETGetZone,NETSetZone }                                // Its number, in clock.c
};

#define SETTINGS        ((int)(sizeof(settings) / sizeof(settings[0])))

/**
 * @brief      Read the settings, if there are any. The storage must have been started.
 */
void SETLoad(void) {
    char data[FILE_SIZE+1],card[FS_MAXFILENAMESIZE+1] = "";
    bool shared = true;
    int32_t h = STGIsAvailable() ? FSOpenMode(FILE_NAME,FSMODE_READ) : -1;
    if (h < 0) return;
    int32_t size = FSRead(h,data,FILE_SIZE);
    FSClose(h);
    data[size < 0 ? 0 : size] = '\0';
    for (char *line = strtok(data,"\r\n");line != NULL;line = strtok(NULL,"\r\n")) {
        char *value = strchr(line,' ');
        if (value == NULL) continue;
        *value++ = '\0';
        const int number = atoi(value);
        if (strcmp(line,"card") == 0) snprintf(card,sizeof(card),"%s",value);
        if (strcmp(line,"shared") == 0) shared = number != 0;
        if (strcmp(line,"directory") == 0) X16SetSharedDirectory(value);
        if (strcmp(line,"cartridge") == 0 && value[0] != '\0' && !X16InsertCartridge(value)) LOG("There is no cartridge %s",value);
        for (int i = 0;i < SETTINGS;i++)
            if (strcmp(line,settings[i].name) == 0 && number >= settings[i].low && number <= settings[i].high) settings[i].set(number);
    }
    if (card[0] != '\0' && !X16InsertCard(card)) { LOG("There is no card %s",card);shared = true; }
    X16SetShared(shared || card[0] == '\0');
}

/**
 * @brief      Write the settings.
 *
 * @return     false if they can't be.
 */
bool SETSave(void) {
    char data[FILE_SIZE];
    int size = 0;
    for (int i = 0;i < SETTINGS;i++) size += snprintf(data + size,sizeof(data) - size,"%s %d\n",settings[i].name,settings[i].get());
    size += snprintf(data + size,sizeof(data) - size,"shared %d\ndirectory %s\ncard %s\ncartridge %s\n",
                                                X16IsShared(),X16GetSharedDirectory(),X16GetCard(),X16GetCartridge());
    if (size >= (int)sizeof(data)) return false;
    int32_t h = STGIsAvailable() ? FSOpenMode(FILE_NAME,FSMODE_WRITE | FSMODE_CREATE) : -1;
    if (h < 0) return false;
    bool ok = FSWrite(h,data,size) == size;
    return FSClose(h) >= 0 && ok;
}
