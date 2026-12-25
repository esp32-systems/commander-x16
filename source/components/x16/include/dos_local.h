// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      dos_local.h
//      Purpose :   The shared directory's DOS : what its files share.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include "x16_local.h"
#include "storage_module.h"

#define DOS_PATH            (256)                                                   // The longest path
#define DOS_NAME            (FS_MAXFILENAMESIZE+1)
#define DOS_OPEN            (4)                                                     // Files and directories open at once
#define DOS_BUFFER          (512)

//
//      The status codes used : the first two digits of the message.
//
enum { DST_OK = 0x00,DST_SCRATCHED = 0x01,DST_PARTITION = 0x02,DST_READ = 0x20,DST_WRITE = 0x25,DST_PROTECTED = 0x26,
       DST_SYNTAX = 0x30,DST_COMMAND = 0x31,DST_LONG = 0x32,DST_BADNAME = 0x33,DST_NONAME = 0x34,DST_PATH = 0x39,
       DST_NOTFOUND = 0x62,DST_EXISTS = 0x63,DST_CHANNEL = 0x70,DST_DIRECTORY = 0x71,DST_POWERON = 0x73,DST_NOTREADY = 0x74,
       DST_ILLEGAL = 0x77,DST_ECHO = 0x79,DST_KEEP = 0xFF };                        // The last : the reply is there already

//
//      dos_names.c : names, on the X16 (ISO-8859-15) and here (UTF-8). Paths here are "/A/B", and all
//      of the storage is "".
//
typedef struct {
    int drive;                                                                      // 0 if it wasn't given
    char path[DOS_PATH],name[DOS_PATH];                                             // As typed
} DOSNAME;

#define DOS_FILES           (1)                                                     // What to look for
#define DOS_DIRECTORIES     (2)
#define DOS_UNPROTECTED     (4)                                                     // and only those not read only

void DOSNamesReset(void);
const char *DOSSkipCommand(const char *text);                                       // To the drive, path or name
bool DOSParseNumber(const char **text,int *number);                                 // false if it's over 255
bool DOSParseName(char *text,DOSNAME *name);                                        // text is changed. false : bad syntax
void DOSRemoveOptions(char *name);                                                  // From the first comma
bool DOSHasWildcards(const char *name);
bool DOSMatches(const char *pattern,const char *name);
void DOSFromUTF8(const char *text,char *name);                                      // DOS_NAME characters
int DOSFindDirectory(const char *path,char *full);                                  // Each returns a status. full is DOS_PATH characters
int DOSFind(const DOSNAME *name,int what,char *full,FSOBJECTINFO *info);
int DOSNewName(const DOSNAME *name,char *full);                                     // Where one would be
int DOSChangeDirectory(const DOSNAME *name);
const char *DOSCurrentDirectory(void);
bool DOSIsRoot(const char *path);
int DOSError(int32_t error);                                                        // FSERR_xxx to a status

//
//      dos_files.c : files that are open.
//
typedef struct {
    bool inUse,reads,writes,changed;                                                // changed : the buffer isn't written yet
    int32_t handle;
    uint32_t position,size;
    uint32_t bufferAt;                                                              // What's in the buffer
    int bufferSize;
    uint8_t *buffer;
} DOSFILE;

bool DOSFilesInitialise(void);
int DOSAllocate(void);                                                              // One of the DOS_OPEN, or -1
void DOSFree(int index);
void DOSFreeAll(void);
int DOSCountOpen(void);
DOSFILE *DOSGetFile(int index);
int DOSOpen(int index,const DOSNAME *name,char mode,bool replace);                  // R W A or M. A status
int DOSClose(int index);
int DOSReadByte(DOSFILE *f);                                                        // -1 at the end
bool DOSWriteByte(DOSFILE *f,uint8_t data);
void DOSSeek(DOSFILE *f,uint32_t position);

//
//      dos_listing.c : a directory, as a program BASIC can list. There is only one at a time.
//
int DOSListOpen(char *text);                                                        // What follows the $. A status
void DOSListClose(void);
bool DOSListRead(uint8_t *data);                                                    // false : this is the last

//
//      dos_commands.c : the command channel.
//
int DOSCommand(uint8_t *command,int length,int *extra);                             // A status, and its first number
extern uint16_t dosJump;                                                            // M-E : where to go, or 0
extern int dosUnit;                                                                 // The device it is

//
//      dos.c
//
void DOSReplyClear(void);                                                           // A reply that isn't a message
void DOSReplyByte(uint8_t data);
DOSFILE *DOSChannelFile(int channel);                                               // NULL if there isn't one
bool DOSTakeChanged(void);                                                          // Has the disk been changed ?
extern bool dosReadOnly;                                                            // W-1
