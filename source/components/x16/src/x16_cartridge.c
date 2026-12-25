// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      x16_cartridge.c
//      Purpose :   Cartridges : ROM and RAM in ROM banks 32 to 255, from a file.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The file is a .crt (the X16 emulator's own kind : a header with a byte for each bank, saying what
//      it is, then the data of those that have any), or just the banks, from 32, which can all be
//      written. The KERNAL starts it if bank 32 has CX16 at $C000.
//
//      The emulator's README has the banks' bytes at 288 in a header of 512, but makecart puts them at
//      256 in one of 480. The size of the file says which it is.
//
//      Banks can keep what is written : NVRAM. That goes in a file beside the cartridge's, with
//      .nvram after its name.
//

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "x16_local.h"
#include "storage_module.h"

#define FIRST_BANK      (X16_ROM_BANKS)
#define BANK            (0x4000)
#define HEADER          (512)
#define SHORT_HEADER    (480)
#define KINDS           (256 - FIRST_BANK)                                          // The banks' bytes, at its end
#define PIECE           (1024)                                                      // How much is looked at in a frame
#define SAVE_FRAMES     (60)

enum { NOTHING,ROM,RAM,RAM_DATA,NVRAM,NVRAM_DATA };

static uint8_t *memory = NULL;                                                      // All of its banks
static uint8_t *kept = NULL;                                                        // The NVRAM ones, as they were saved
static uint8_t *nvram[KINDS];                                            // Those
static int nvramBanks = 0,looking = 0,saveIn = 0;
static char cartridgeName[FS_MAXFILENAMESIZE * 2 + 1] = "";

/**
 * @brief      The name of the NVRAM's file.
 */
static char *_NVRAMName(void) {
    static char name[sizeof(cartridgeName) + 8];
    snprintf(name,sizeof(name),"%s.nvram",cartridgeName);
    return name;
}

static void _Save(void) {
    saveIn = 0;
    int32_t file = FSOpenMode(_NVRAMName(),FSMODE_READ | FSMODE_WRITE | FSMODE_CREATE);
    bool ok = file >= 0;
    for (int i = 0;i < nvramBanks && ok;i++) ok = FSWrite(file,nvram[i],BANK) == BANK;
    if (file >= 0) FSClose(file);
    if (!ok) LOG("Can't write %s",_NVRAMName());
}

static void _Load(void) {
    int32_t file = FSOpenMode(_NVRAMName(),FSMODE_READ);
    if (file < 0) return;
    for (int i = 0;i < nvramBanks;i++) if (FSRead(file,nvram[i],BANK) != BANK) break;
    FSClose(file);
}

/**
 * @brief      Take the cartridge out.
 */
void X16RemoveCartridge(void) {
    if (saveIn != 0) _Save();
    for (int i = FIRST_BANK;i < 256;i++) X16SetROMBank(i,NULL,false);
    free(memory);free(kept);
    memory = kept = NULL;nvramBanks = looking = 0;cartridgeName[0] = '\0';
}

/**
 * @brief      Put in the banks a file has.
 *
 * @param[in]  file   It, after any header
 * @param[in]  kinds  What each bank is, from FIRST_BANK
 *
 * @return     false if there isn't the memory, or the file is too short.
 */
static bool _ReadBanks(int32_t file,const uint8_t *kinds) {
    int banks = 0,keeps = 0;
    for (int i = FIRST_BANK;i < 256;i++) {
        const int kind = kinds[i - FIRST_BANK];
        if (kind != NOTHING) banks++;
        if (kind == NVRAM || kind == NVRAM_DATA) keeps++;
    }
    if (banks == 0 || (memory = calloc(banks,BANK)) == NULL) return false;
    if (keeps != 0 && (kept = malloc(keeps * BANK)) == NULL) return false;
    uint8_t *next = memory;
    for (int i = FIRST_BANK;i < 256;i++) {
        const int kind = kinds[i - FIRST_BANK];
        if (kind == NOTHING) continue;
        if (kind & 1) {                                                             // (The odd ones have data.)
            const int32_t size = FSRead(file,next,BANK);
            if (size <= 0) return false;                                            // The last can be short
        }
        X16SetROMBank(i,next,kind != ROM);
        if (kind == NVRAM || kind == NVRAM_DATA) nvram[nvramBanks++] = next;
        next += BANK;
    }
    return true;
}

/**
 * @brief      Find the banks' bytes in a .crt, and where its data starts.
 *
 * @param[in]  header  Its first 512 bytes
 * @param[in]  size    Of the file
 * @param      kinds   Put here
 *
 * @return     How long the header is.
 */
static int _ReadHeader(const uint8_t *header,int32_t size,uint8_t *kinds) {
    int32_t data = 0;
    for (int i = 0;i < KINDS;i++) if (header[SHORT_HEADER - KINDS + i] & 1) data += BANK;
    const int length = (size == SHORT_HEADER + data) ? SHORT_HEADER : HEADER;
    memcpy(kinds,header + length - KINDS,KINDS);
    return length;
}

/**
 * @brief      Put a cartridge in. Reset after this.
 *
 * @param[in]  name  Its file, on the storage
 *
 * @return     false if it can't be read : there is none then.
 */
bool X16InsertCartridge(const char *name) {
    uint8_t header[HEADER] = { 0 },kinds[KINDS];
    X16RemoveCartridge();
    snprintf(cartridgeName,sizeof(cartridgeName),"%s",name);
    int32_t file = FSOpenMode(cartridgeName,FSMODE_READ);
    if (file < 0) { cartridgeName[0] = '\0';return false; }
    const int32_t size = FSSize(file);
    const bool isCRT = FSRead(file,header,HEADER) >= SHORT_HEADER && memcmp(header,"CX16 CARTRIDGE\r\n",16) == 0;
    int start = 0;
    if (isCRT) start = _ReadHeader(header,size,kinds);
    else for (int i = 0;i < KINDS;i++) kinds[i] = (i * BANK < size) ? RAM_DATA : NOTHING;
    for (int i = 0;i < KINDS;i++) if (kinds[i] > NVRAM_DATA) kinds[i] = NOTHING;
    bool ok = FSSeek(file,start) == 0 && _ReadBanks(file,kinds);
    FSClose(file);
    if (!ok) { X16RemoveCartridge();return false; }
    if (nvramBanks != 0) _Load();
    for (int i = 0;i < nvramBanks;i++) memcpy(kept + i * BANK,nvram[i],BANK);
    return true;
}

const char *X16GetCartridge(void) { return cartridgeName; }

/**
 * @brief      Each frame : look at some of the NVRAM. If it has changed, save it all a second later.
 */
void X16CartridgeFrame(void) {
    if (nvramBanks == 0) return;
    uint8_t *now = nvram[looking / BANK] + looking % BANK;
    if (memcmp(now,kept + looking,PIECE) != 0) { memcpy(kept + looking,now,PIECE);saveIn = SAVE_FRAMES; }
    looking = (looking + PIECE) % (nvramBanks * BANK);
    if (saveIn != 0 && --saveIn == 0) _Save();
}

/**
 * @brief      The X16 is closing : save what hasn't been yet.
 */
void X16CartridgeClose(void) {
    if (nvramBanks != 0) for (int i = 0;i < nvramBanks * (BANK / PIECE);i++) {
        X16CartridgeFrame();
    }
    if (saveIn != 0) _Save();
}
