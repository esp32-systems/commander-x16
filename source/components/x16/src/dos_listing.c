// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      dos_listing.c
//      Purpose :   The shared directory's DOS : listing a directory.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      It looks like a program : an address, then lines, each a link, a number (the size, in blocks
//      of 256 bytes) and text. The link is never 0 but at the end. After the $ can be =T for the
//      times, =L for the size in K and more, =C for the current directory and those it is in, or =P for
//      the partitions, then :<name>, and =D or =P (directories, or files, only) and =A (hidden ones too).
//

#include "dos_local.h"

static struct {
    enum { CLOSED,ENTRIES,PARTITION,PATH,FREE,END } next;                           // What the next line is
    int slot;                                                                       // Which of the DOS_OPEN it is using
    int32_t handle;
    bool times,isLong;
    char filter[2],pattern[DOS_PATH],path[DOS_PATH];
    int dots;                                                                       // . and .. to do, if not the root
    uint8_t line[DOS_NAME + 100];
    int size,position;
} list;

static void _Byte(uint8_t c) { if (list.size < (int)sizeof(list.line)) list.line[list.size++] = c; }
static void _Text(const char *s) { while (*s != '\0') _Byte(*s++); }

/**
 * @brief      A size in K, M or G.
 *
 * @return     The number to show with it
 */
static uint16_t _Units(uint32_t k,char *unit) {
    *unit = 'K';
    if (k > 0xFFFF) { k >>= 10;*unit = 'M'; }
    if (k > 0xFFFF) { k >>= 10;*unit = 'G'; }
    return k;
}

static bool _HasFilter(char c) { return list.filter[0] == c || list.filter[1] == c; }

/**
 * @brief      Add an entry to the line.
 */
static void _Entry(const char *name,const FSOBJECTINFO *info) {
    uint32_t blocks = (info->size + 255ull) >> 8;
    char unit = 0,text[60];
    if (blocks > 0xFFFF) blocks = 0xFFFF;
    if (list.isLong) blocks = _Units(info->size >> 10,&unit);
    _Byte(1);_Byte(1);_Byte(blocks);_Byte(blocks >> 8);
    if (list.isLong) { _Byte(unit);_Byte('B'); }
    if (blocks >= 10000) _Byte(0x14);                                               // (So they line up : a delete)
    for (uint32_t i = blocks < 10 ? 3 : blocks < 100 ? 2 : blocks < 1000 ? 1 : 0;i > 0;i--) _Byte(' ');
    _Byte('"');_Text(name);_Byte('"');_Byte(' ');
    for (int i = strlen(name) + 1;i < 17;i++) _Byte(' ');
    _Text(info->isDirectory ? "DIR" : "PRG");_Byte(info->isProtected ? '<' : ' ');
    if (list.times) {
        snprintf(text,sizeof(text)," %04d-%02d-%02d %02d:%02d:%02d ",1980 + (info->date >> 9),(info->date >> 5) & 15,
                 info->date & 31,info->time >> 11,(info->time >> 5) & 63,(info->time & 31) * 2);
        _Text(text);
    }
    if (list.isLong) {
        const int attributes = info->isDirectory * 0x10 + info->isHidden * 2 + info->isProtected;
        snprintf(text,sizeof(text),"%02X %08X ",attributes,(unsigned)info->size);
        _Text(text);
    }
    _Byte(0);
}

/**
 * @brief      The next entry of the directory that is wanted.
 *
 * @return     false if there are no more.
 */
static bool _NextEntry(void) {
    FSOBJECTINFO info;
    char name[DOS_NAME];
    while (true) {
        memset(&info,0,sizeof(info));
        if (list.dots > 0) {                                                        // (FatFs leaves these out)
            strcpy(info.name,list.dots-- == 2 ? "." : "..");
            info.isDirectory = true;info.date = 0x21;
        } else {
            const int32_t error = FSReadDirectory(list.handle,&info);
            if (error == FSERR_BADNAME || error == FSERR_EXIST) continue;
            if (error != 0) return false;
            if (strcmp(info.name,".") == 0 || strcmp(info.name,"..") == 0) continue;
        }
        DOSFromUTF8(info.name,name);
        if (list.pattern[0] != '\0' && !DOSMatches(list.pattern,name)) continue;
        if (info.isHidden && !_HasFilter('A')) continue;
        if (_HasFilter(info.isDirectory ? 'P' : 'D')) continue;
        _Entry(name,&info);
        return true;
    }
}

/**
 * @brief      Make the next line.
 */
static void _NextLine(void) {
    FSOBJECTINFO info = { .isDirectory = true,.date = 0x21 };
    char unit,name[DOS_NAME];
    list.size = list.position = 0;
    if (list.next == ENTRIES && !_NextEntry()) list.next = FREE;
    if (list.next == PATH) {                                                        // Up to the root
        const bool isRoot = DOSIsRoot(list.path);
        char *slash = strrchr(list.path,'/');
        DOSFromUTF8(isRoot ? "/" : slash + 1,name);
        _Entry(name,&info);
        if (isRoot) list.next = FREE; else *slash = '\0';
        return;
    }
    if (list.next == PARTITION) {
        _Byte(1);_Byte(1);_Byte(1);_Byte(0);_Text("   \"SHARED\"           FAT32");_Byte(0);
        _Byte(0);_Byte(0);
        list.next = END;
        return;
    }
    if (list.next == FREE && list.size == 0) {
        const uint16_t number = _Units(FSFreeSpace(),&unit);
        _Byte(1);_Byte(1);_Byte(number);_Byte(number >> 8);_Byte(unit);_Text("B FREE.");_Byte(0);
        _Byte(0);_Byte(0);
        list.next = END;
    }
}

/**
 * @brief      Read the options, and a name into it.
 *
 * @param      text  What is after the $
 */
static int _Options(char *text,DOSNAME *name) {
    list.next = ENTRIES;
    if (text[0] == '=' && (text[1] == 'T' || text[1] == 'L')) {
        list.times = true;list.isLong = text[1] == 'L';text += 2;
    } else if (text[0] == '=' && (text[1] == 'C' || text[1] == 'P')) {
        list.next = (text[1] == 'C') ? PATH : PARTITION;text += strlen(text);
    }
    if (!DOSParseName(text,name)) return DST_SYNTAX;
    char *options = strchr(name->name,'=');
    if (options != NULL) {
        *options++ = '\0';
        list.filter[0] = (*options == ',') ? 0 : *options;
        options = strchr(options,',');
        if (options != NULL) list.filter[1] = options[1];
    }
    DOSRemoveOptions(name->name);
    strcpy(list.pattern,name->name);
    return (name->drive > 1) ? DST_NOTREADY : DST_OK;
}

int DOSListOpen(char *text) {
    DOSNAME name;
    DOSListClose();
    memset(&list,0,sizeof(list));list.slot = list.handle = -1;
    int status = _Options(text,&name);
    if (status == DST_OK) status = DOSFindDirectory(name.path,list.path);
    if (status == DST_OK && (list.slot = DOSAllocate()) < 0) status = DST_CHANNEL;
    if (status == DST_OK) {
        list.handle = FSOpenDirectory(list.path[0] == '\0' ? "/" : list.path);
        status = DOSError(list.handle);
    }
    if (status != DST_OK) { DOSListClose();return status; }
    list.dots = DOSIsRoot(list.path) ? 0 : 2;
    _Byte(0x01);_Byte(0x08);_Byte(1);_Byte(1);_Byte(list.next == PARTITION ? 255 : name.drive);_Byte(0);
    _Byte(0x12);_Text(list.next == PARTITION ? "\"CMDR-DOS SD CARD\"  MBR " : "\"SHARED          \" FAT32");
    _Byte(0);
    return DST_OK;
}

void DOSListClose(void) {
    if (list.next == CLOSED) return;
    if (list.handle >= 0) FSCloseDirectory(list.handle);
    if (list.slot >= 0) DOSFree(list.slot);
    list.next = CLOSED;list.size = list.position = 0;
}

bool DOSListRead(uint8_t *data) {
    *data = 0;
    if (list.position == list.size) {
        if (list.next == CLOSED || list.next == END) return false;                  // The last byte is the link's second.
        _NextLine();
    }
    *data = list.line[list.position++];
    return true;
}
