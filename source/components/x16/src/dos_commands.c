// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      dos_commands.c
//      Purpose :   The shared directory's DOS : the commands sent to channel 15.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The disk's own commands (blocks, formatting, partitions) make no sense here, and say so.
//

#include "dos_local.h"

uint16_t dosJump = 0;
int dosUnit = 8;

/**
 * @brief      I : is the drive there ?
 */
static int _Initialise(const char *text) {
    int drive;
    text = DOSSkipCommand(text);
    if (!DOSParseNumber(&text,&drive)) return DST_SYNTAX;
    return (drive > 1) ? DST_NOTREADY : DST_OK;
}

/**
 * @brief      Read the name after a command. The options after it are ignored.
 */
static bool _Name(char *text,DOSNAME *name) {
    if (!DOSParseName((char *)DOSSkipCommand(text),name)) return false;
    DOSRemoveOptions(name->name);
    return true;
}

/**
 * @brief      R:new=old
 */
static int _Rename(char *text) {
    DOSNAME to,from;
    char toFull[DOS_PATH],fromFull[DOS_PATH];
    FSOBJECTINFO info;
    char *old = strchr(text,'=');
    if (old == NULL) return DST_NONAME;
    *old++ = '\0';
    if (!_Name(text,&to) || !DOSParseName(old,&from)) return DST_SYNTAX;
    DOSRemoveOptions(from.name);
    if (DOSHasWildcards(to.name)) return DST_BADNAME;
    if (to.name[0] == '\0' || from.name[0] == '\0') return DST_NONAME;
    if (to.drive != from.drive) return DST_COMMAND;
    if (dosReadOnly) return DST_PROTECTED;
    if (DOSCountOpen() == DOS_OPEN) return DST_CHANNEL;
    int status = DOSFind(&from,DOS_FILES | DOS_DIRECTORIES,fromFull,&info);
    if (status != DST_OK) return status;
    if (DOSFind(&to,DOS_FILES | DOS_DIRECTORIES,toFull,&info) == DST_OK) return DST_EXISTS;
    status = DOSNewName(&to,toFull);
    return (status != DST_OK) ? status : DOSError(FSRename(fromFull,toFull));
}

/**
 * @brief      S:name,name... Files that are read only are left.
 *
 * @param      count  How many went
 */
static int _Scratch(char *text,int *count) {
    text = (char *)DOSSkipCommand(text);
    if (dosReadOnly) return DST_PROTECTED;
    if (DOSCountOpen() == DOS_OPEN) return DST_CHANNEL;
    while (text != NULL) {
        DOSNAME name;
        char full[DOS_PATH];
        FSOBJECTINFO info;
        int status;
        char *next = strchr(text,',');
        if (next != NULL) *next++ = '\0';
        if (!DOSParseName(text,&name)) return DST_SYNTAX;
        if (name.name[0] == '\0') return DST_NONAME;
        while ((status = DOSFind(&name,DOS_FILES | DOS_UNPROTECTED,full,&info)) == DST_OK) {
            const int32_t error = FSRemove(full);
            if (error != 0) return DOSError(error);
            (*count)++;
        }
        if (status != DST_NOTFOUND) return status;
        text = next;
    }
    return DST_SCRATCHED;
}

/**
 * @brief      Copy a file to the end of one that is open.
 */
static int _CopyFile(DOSFILE *to,const DOSNAME *name) {
    const int index = DOSAllocate();
    if (index < 0) return DST_CHANNEL;
    DOSFILE *from = DOSGetFile(index);
    const int status = DOSOpen(index,name,'R',false);
    int data;
    bool ok = true;
    while (status == DST_OK && ok && (data = DOSReadByte(from)) >= 0) ok = DOSWriteByte(to,data);
    const bool all = from->position == from->size;
    DOSClose(index);
    return (status != DST_OK) ? status : !ok ? DST_WRITE : all ? DST_OK : DST_READ;
}

/**
 * @brief      C:new=file,file...
 */
static int _Copy(char *text) {
    DOSNAME name;
    if (strchr(text,':') == NULL) return DST_COMMAND;                               // (Copying a whole partition)
    char *from = strchr(text,'=');
    if (from == NULL) return DST_NONAME;
    *from++ = '\0';
    if (!DOSParseName((char *)DOSSkipCommand(text),&name)) return DST_SYNTAX;
    if (name.name[0] == '\0') return DST_NONAME;
    const int index = DOSAllocate();
    if (index < 0) return DST_CHANNEL;
    int status = DOSOpen(index,&name,'W',false);
    if (status == DST_OK && *from == '\0') status = DST_NONAME;
    while (status == DST_OK && from != NULL && *from != '\0') {
        char *next = strchr(from,',');
        if (next != NULL) *next++ = '\0';
        if (!DOSParseName(from,&name)) status = DST_SYNTAX;
        else if (name.name[0] == '\0') status = DST_NONAME;
        else status = _CopyFile(DOSGetFile(index),&name);
        from = next;
    }
    const int closed = DOSClose(index);
    return (status != DST_OK) ? status : closed;
}

/**
 * @brief      MD: and RD: . RD says how many went, as S does.
 */
static int _Directory(char *text,bool make,int *count) {
    DOSNAME name;
    char full[DOS_PATH];
    FSOBJECTINFO info;
    if (!_Name(text,&name)) return DST_SYNTAX;
    if (make && DOSHasWildcards(name.name)) return DST_BADNAME;
    if (dosReadOnly) return DST_PROTECTED;
    if (DOSCountOpen() == DOS_OPEN) return DST_CHANNEL;
    int status = DOSFind(&name,make ? DOS_FILES | DOS_DIRECTORIES : DOS_DIRECTORIES,full,&info);
    if (make) {
        if (status == DST_OK) return DST_EXISTS;
        status = DOSNewName(&name,full);
        return (status != DST_OK) ? status : DOSError(FSCreateDirectory(full));
    }
    const char *current = DOSCurrentDirectory();                                    // Not the one we're in, or above it
    const int size = (status == DST_OK) ? strlen(full) : 0;
    if (status == DST_OK && !(strncmp(current,full,size) == 0 && (current[size] == '\0' || current[size] == '/')) &&
        FSRemove(full) == 0) *count = 1;
    return (status == DST_NOTREADY) ? status : DST_SCRATCHED;
}

/**
 * @brief      L changes whether a file is read only, F-L makes it and F-U doesn't.
 */
static int _Lock(char *text,char how) {
    DOSNAME name;
    char full[DOS_PATH];
    FSOBJECTINFO info;
    if (!_Name(text,&name)) return DST_SYNTAX;
    if (name.name[0] == '\0') return DST_NONAME;
    if (dosReadOnly) return DST_PROTECTED;
    if (DOSCountOpen() == DOS_OPEN) return DST_CHANNEL;
    const int status = DOSFind(&name,DOS_FILES | DOS_DIRECTORIES,full,&info);
    if (status != DST_OK) return status;
    return DOSError(FSProtect(full,how == 'L' || (how == 'T' && !info.isProtected)));
}

/**
 * @brief      CP : change partition. There is only 1.
 */
static int _Partition(int number,int *extra) {
    *extra = number;
    return (number == 1) ? DST_PARTITION : DST_ILLEGAL;
}

/**
 * @brief      G-P : what a partition is, in 30 bytes.
 */
static int _GetPartition(const uint8_t *command,int length) {
    const int number = (length < 4 || command[3] == 255) ? 1 : command[3];
    static const char name[] = "SHARED";
    DOSReplyClear();
    DOSReplyByte(number == 1 ? 0x0C : 0);DOSReplyByte(0);DOSReplyByte(number);
    for (int i = 0;i < 15;i++) DOSReplyByte(number != 1 ? 0 : i < (int)sizeof(name) - 1 ? name[i] : 0xA0);
    for (int i = 0;i < 12;i++) DOSReplyByte(0);                                     // Where it is, and how big
    return DST_KEEP;
}

/**
 * @brief      P and T : the position in a channel's file.
 */
static int _Position(const uint8_t *command,int length,bool set) {
    DOSFILE *f = DOSChannelFile(length > 1 ? command[1] & 15 : 0);
    char text[32];
    if (f == NULL) return DST_CHANNEL;
    if (set) {
        DOSSeek(f,command[2] | (command[3] << 8) | (command[4] << 16) | ((uint32_t)command[5] << 24));
        return DST_OK;
    }
    snprintf(text,sizeof(text),"07,%08X %08X,00,00",(unsigned)f->position,(unsigned)f->size);
    DOSReplyClear();
    for (const char *p = text;*p != '\0';p++) DOSReplyByte(*p);
    return DST_KEEP;
}

/**
 * @brief      M-R, M-W and M-E.
 */
static int _Memory(const uint8_t *command) {
    const uint16_t address = command[3] | (command[4] << 8);
    const int size = (command[5] == 0) ? 256 : command[5];
    switch(command[2]) {
        case 'R':
            DOSReplyClear();
            for (int i = 0;i < size;i++) DOSReplyByte(X16ReadMemory(address + i));
            return DST_KEEP;
        case 'W':
            for (int i = 0;i < size && i < 250;i++) X16WriteMemory(address + i,command[6 + i]);
            return DST_OK;
        case 'E':
            dosJump = address;
            return DST_OK;
    }
    return DST_COMMAND;
}

/**
 * @brief      The U commands. U0> has more.
 */
static int _User(const uint8_t *command) {
    switch(command[1] & 15) {
        case 0:
            if (command[2] != '>') return DST_OK;
            if (command[3] >= 8 && command[3] < 16) { dosUnit = command[3];return DST_OK; }
            return (command[3] != 0 && strchr("SRTBVD",command[3]) != NULL) ? DST_OK : DST_COMMAND;
        case 10:                                                                    // UJ is a reset.
            DOSFreeAll();DOSNamesReset();dosUnit = 8;
            return DST_POWERON;
        case 9:
            return DST_POWERON;
    }
    return DST_COMMAND;
}

/**
 * @brief      Do a command.
 *
 * @param      command  It, with room for a 0 after it (it is changed)
 * @param      extra    The first of the two numbers after the message
 */
int DOSCommand(uint8_t *command,int length,int *extra) {
    char *text = (char *)command;
    DOSNAME name;
    command[length] = 0;
    const uint8_t second = (length > 1) ? command[1] : 0,third = (second == '-') ? command[2] : 0;
    switch(command[0]) {
        case 'I':   return _Initialise(text);
        case 'N':   return DST_ILLEGAL;                                             // (It won't format the one in use.)
        case 'R':
            if (second == 'D') return _Directory(text,false,extra);
            return (second == '-') ? DST_COMMAND : _Rename(text);
        case 'S':
            if (third == '8' || third == 'D') { dosUnit = 8;return DST_OK; }
            if (third == '9') { dosUnit = 9;return DST_OK; }
            return (second == '-') ? DST_COMMAND : _Scratch(text,extra);
        case 'C':
            if (second == 'P') {
                int number;
                const char *p = DOSSkipCommand(text);
                DOSParseNumber(&p,&number);
                return _Partition(number & 255,extra);
            }
            if (second == 0xD0) return _Partition(command[2],extra);
            if (second != 'D') return _Copy(text);
            return _Name(text,&name) ? DOSChangeDirectory(&name) : DST_SYNTAX;
        case 'L':   return _Lock(text,'T');
        case 'F':   return (third == 'L' || third == 'U') ? _Lock(text,third) : DST_COMMAND;
        case 'G':
            if (third == 'P') return _GetPartition(command,length);
            if (third != 'D') return DST_COMMAND;
            DOSReplyClear();DOSReplyByte(DOSTakeChanged());
            return DST_KEEP;
        case 'M':
            return (second == 'D') ? _Directory(text,true,extra) : (second == '-') ? _Memory(command) : DST_COMMAND;
        case 'W':
            if (third != '0' && third != '1') return DST_COMMAND;
            dosReadOnly = third == '1';
            return DST_OK;
        case 'P':   return _Position(command,length,true);
        case 'T':   return _Position(command,length,false);
        case 'U':   return _User(command);
        case 'B':                                                                   // (DOS's authors, and then us)
            if (third == '?') { strcpy(text + 1,"CMDR-DOS BY MICHAEL STEIL");return DST_ECHO; }
            if (third == '*') { strcpy(text + 1,"SHARED DIRECTORY OF THE TWIN");return DST_ECHO; }
            return DST_COMMAND;
        case 0xFF:  return DST_ECHO;
    }
    return DST_COMMAND;
}
