// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      dos.c
//      Purpose :   The shared directory's DOS : device 8 is a directory on the PC, or the board's card.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The KERNAL calls its DOS through a table at the start of ROM bank 2, for device 8. If the shared
//      directory is on, an STP is put at each entry of the table that is used. When the CPU stops at one
//      the call is done here, and returned from. So nothing is slower because this is here, and the KERNAL
//      doesn't know. It isn't a disk, so the ROM's own DOS isn't run. See documents/limits.md.
//
//      Every channel has a file, the directory, or nothing. 15 is for commands and their replies.
//

#include "dos_local.h"

#define DOS_BANK            (2)
#define DOS_TABLE           (0xC000)
#define NONE                (-1)                                                    // What a channel has, if not a file
#define LISTING             (-2)
#define COMMANDS            (-3)
#define EOI                 (0x40)
#define FLAG_ERROR          (0x20)                                                  // In the KERNAL's DOS flags
#define FLAG_ACTIVE         (0x10)

enum { SECOND = 0,TKSA,ACPTR,CIOUT,UNTLK,UNLSN,LISTEN,TALK,INITIALISE = 15,SETTIME,MACPTR,MCIOUT };

bool dosReadOnly = false;
static bool enabled = false,ready = false,changed = true;
static uint16_t statusAddress = 0,flagsAddress = 0;                                 // The KERNAL's. 0 if not found
static int8_t channels[16];
static int channel = 0,listenCommand = 0,talking = NONE;
static uint8_t input[257];                                                          // A name, or a command
static int inputSize = 0;
static bool inputLong = false;
static uint8_t reply[260];
static int replySize = 0,replyPosition = 0;

// *******************************************************************************************
//
//                                      Replies
//
// *******************************************************************************************

static const struct { uint8_t status;const char *text; } messages[] = {
    { DST_OK," OK" },{ DST_SCRATCHED," FILES SCRATCHED" },{ DST_PARTITION,"PARTITION SELECTED" },
    { DST_READ,"READ ERROR" },{ DST_WRITE,"WRITE ERROR" },{ DST_PROTECTED,"WRITE PROTECT ON" },
    { DST_NOTFOUND," FILE NOT FOUND" },{ DST_EXISTS,"FILE EXISTS" },{ DST_CHANNEL,"NO CHANNEL" },
    { DST_DIRECTORY,"DIRECTORY ERROR" },{ DST_POWERON,"CMDR-DOS V1.0 X16" },{ DST_NOTREADY,"DRIVE NOT READY" },
    { DST_ILLEGAL,"SELECTED PARTITION ILLEGAL" }
};

void DOSReplyClear(void) { replySize = replyPosition = 0; }
void DOSReplyByte(uint8_t data) { if (replySize < (int)sizeof(reply)) reply[replySize++] = data; }

/**
 * @brief      Make the reply a message.
 *
 * @param[in]  extra  The first number after it
 */
static void _SetStatus(int status,int extra) {
    char text[330];
    const char *message = (status == DST_ECHO) ? (char *)input + 1 : "SYNTAX ERROR";
    if (status == DST_KEEP) return;
    for (int i = 0;i < (int)(sizeof(messages) / sizeof(messages[0]));i++)
        if (messages[i].status == status) message = messages[i].text;
    snprintf(text,sizeof(text),"%02X,%s,%02d,00",status,message,extra);
    DOSReplyClear();
    for (const char *p = text;*p != '\0';p++) DOSReplyByte(*p);
    if (flagsAddress != 0) {                                                        // The light flashes for an error.
        lowRAM[flagsAddress] &= ~FLAG_ERROR;
        if (status >= 0x10 && status != DST_POWERON) lowRAM[flagsAddress] |= FLAG_ERROR;
    }
}

bool DOSTakeChanged(void) { const bool was = changed;changed = false;return was; }

// *******************************************************************************************
//
//                                      Channels
//
// *******************************************************************************************

static void _SetIOStatus(uint8_t set,bool clear) {
    if (statusAddress != 0) lowRAM[statusAddress] = (clear ? 0 : lowRAM[statusAddress]) | set;
}

DOSFILE *DOSChannelFile(int n) { return (channels[n] >= 0) ? DOSGetFile(channels[n]) : NULL; }

/**
 * @brief      Close what a channel has.
 */
static void _CloseChannel(int n) {
    if (channels[n] == LISTING) DOSListClose();
    if (channels[n] >= 0) {
        const int status = DOSClose(channels[n]);
        if (status != DST_OK) _SetStatus(status,0);
    }
    channels[n] = NONE;
}

static void _CloseAll(void) {
    for (int i = 0;i < 16;i++) { if (ready) _CloseChannel(i);channels[i] = NONE; }
    channels[15] = COMMANDS;
    talking = NONE;channel = inputSize = 0;inputLong = false;
}

/**
 * @brief      A name has been sent to a channel : open it.
 */
static void _OpenChannel(void) {
    DOSNAME name;
    char *text = (char *)input;
    input[inputSize] = '\0';
    _CloseChannel(channel);
    if (channel == 0 && input[0] == '$') {
        const int status = DOSListOpen(text + 1);
        _SetStatus(status,0);
        if (status != DST_CHANNEL) channels[channel] = LISTING;                     // (Reading it then ends at once.)
        return;
    }
    const bool replace = input[0] == '@' && strchr(text,':') != NULL;
    if (!DOSParseName(text + replace,&name)) { _SetStatus(DST_SYNTAX,0);return; }
    char mode = 'R';
    char *option = strchr(name.name,',');                                           // ,type,mode : the type doesn't matter
    if (option != NULL && option[1] != '\0') option = strchr(option + 2 - (option[1] == ','),',');
    if (option != NULL && option[1] != '\0' && option[1] != ',') mode = option[1];
    name.name[strcspn(name.name,"=")] = '\0';DOSRemoveOptions(name.name);
    if (name.name[0] == '\0') { _SetStatus(DST_NONAME,0);return; }
    if (channel == 0) mode = 'R';
    if (channel == 1 && mode != 'A') mode = 'W';
    if (mode != 'W' && mode != 'A' && mode != 'M') mode = 'R';
    const int index = DOSAllocate();
    const int status = (index < 0) ? DST_CHANNEL : DOSOpen(index,&name,mode,replace);
    if (status == DST_OK) channels[channel] = index; else if (index >= 0) DOSFree(index);
    _SetStatus(status,0);
}

/**
 * @brief      Read a byte from the channel that is talking.
 */
static uint8_t _ReadByte(void) {
    DOSFILE *f = (talking >= 0) ? DOSGetFile(talking) : NULL;
    uint8_t data = 0;
    int next = -1;
    switch(talking) {
        case COMMANDS:
            if (replyPosition < replySize) { _SetIOStatus(0,true);return reply[replyPosition++]; }
            _SetStatus(DST_OK,0);_SetIOStatus(EOI,false);
            return 13;
        case LISTING:
            if (DOSListRead(&data)) _SetIOStatus(0,true); else _SetIOStatus(EOI,false);
            return data;
        case NONE:
            _SetIOStatus(EOI | 2,false);                                            // The end, and it wasn't there.
            return 199;
    }
    if (f->reads) next = DOSReadByte(f);
    if (next < 0 || f->position >= f->size) {                                       // That was the last. It closes itself.
        _CloseChannel(channel);talking = NONE;
        _SetIOStatus(EOI,false);
    } else _SetIOStatus(0,true);
    return (next < 0) ? 0 : next;
}

/**
 * @brief      Write a byte to the channel that is listening.
 */
static void _WriteByte(uint8_t data) {
    _SetIOStatus(0,true);
    if (channel == 15 || listenCommand == 0xF0) {
        if (inputSize == 256) inputLong = true; else input[inputSize++] = data;
        return;
    }
    DOSFILE *f = DOSChannelFile(channel);
    if (f == NULL || !f->writes) _SetIOStatus(0x80,true);                           // Device not present
    else if (!DOSWriteByte(f,data)) { _SetStatus(DST_WRITE,0);_SetIOStatus(1,true); }
}

// *******************************************************************************************
//
//                                      The block calls
//
// *******************************************************************************************

/**
 * @brief      Step an address on, into the next RAM bank after $BFFF.
 */
static uint16_t _Next(uint16_t address) {
    if (++address != 0xC000) return address;
    X16WriteMemory(0,lowRAM[0] + 1);
    return 0xA000;
}

/**
 * @brief      Read or write a block : YX is where, A how many (0 : to the end of the 512 byte block, or
 *             256), and C set doesn't step the address, so it can be VERA's data port.
 *
 * @return     false if this isn't for a file : the KERNAL then does it a byte at a time.
 */
static bool _Block(bool reading) {
    const int slot = reading ? talking : channels[channel];
    if (slot < 0) return false;
    DOSFILE *f = DOSGetFile(slot);
    uint16_t address = c02.x | (c02.y << 8);
    const bool step = (c02.p & C02_P_C) == 0;
    int wanted = c02.a,done = 0,data;
    bool ok = true;
    _SetIOStatus(0,true);
    if (wanted == 0) wanted = reading ? DOS_BUFFER - (f->position & (DOS_BUFFER - 1)) : 256;
    if (reading) {
        while (f->reads && done < wanted && (data = DOSReadByte(f)) >= 0) {
            X16WriteMemory(address,data);
            if (step) address = _Next(address);
            done++;
        }
        if (!f->reads || f->position >= f->size) {
            _CloseChannel(channel);talking = NONE;
            _SetIOStatus(EOI,false);
        }
    } else {
        while (f->writes && ok && done < wanted) {
            ok = DOSWriteByte(f,X16BusRead(address));
            if (step) address = _Next(address);
            done++;
        }
        if (!ok) _SetStatus(DST_WRITE,0);
        if (!ok || !f->writes) { _CloseChannel(channel);_SetIOStatus(1,false); }
    }
    c02.x = done;c02.y = done >> 8;
    return true;
}

// *******************************************************************************************
//
//                                      The calls
//
// *******************************************************************************************

/**
 * @brief      SECOND, after LISTEN : A is what to do ($F0 open, $E0 close, $60 write), and the channel.
 */
static void _Second(void) {
    listenCommand = c02.a & 0xF0;channel = c02.a & 15;
    if (channel == 15) _SetIOStatus(0,true);
    else if (listenCommand == 0xF0) { inputSize = 0;inputLong = false; }
    else if (listenCommand == 0xE0) _CloseChannel(channel);
}

/**
 * @brief      UNLISTEN : that's all of the name, or command.
 */
static void _Unlisten(void) {
    int extra = 0;
    if (inputLong) _SetStatus(DST_LONG,0);
    else if (channel == 15) {
        if (inputSize != 0) {
            const int status = DOSCommand(input,inputSize,&extra);
            if (status == DST_POWERON) changed = true;
            _SetStatus(status,extra);
        }
    } else if (listenCommand == 0xF0) _OpenChannel();
    inputSize = 0;inputLong = false;
}

/**
 * @brief      Do a call. The registers are the CPU's, and a set C is it failing.
 *
 * @return     C
 */
static bool _Call(int call) {
    switch(call) {
        case SECOND:    _Second();break;
        case TKSA:      channel = c02.a & 15;talking = channels[channel];break;
        case ACPTR:     c02.a = _ReadByte();break;
        case CIOUT:     _WriteByte(c02.a);break;
        case UNLSN:     _Unlisten();break;
        case LISTEN:
        case TALK:      return c02.a != dosUnit || !STGIsAvailable();
        case INITIALISE:_CloseAll();dosUnit = 8;_SetStatus(DST_POWERON,0);break;
        case MACPTR:    return !_Block(true);
        case MCIOUT:    return !_Block(false);
    }
    return false;                                                                   // (UNTLK and SETTIME do nothing.)
}

/**
 * @brief      The CPU has stopped. Is it at one of our STPs ? If so, do it, and return from it.
 *
 * @return     false if it is a program's own.
 */
bool DOSStopped(void) {
    const int offset = (uint16_t)(c02.pc - 1 - DOS_TABLE);
    if (!enabled || offset > MCIOUT * 3 || offset % 3 != 0 || X16GetROMBank() != DOS_BANK) return false;
    c02.stopped = false;
    const bool failed = _Call(offset / 3);                                          // (It may use C, so that isn't changed yet.)
    c02.p &= ~(C02_P_C | C02_P_N | C02_P_Z);
    if (failed) c02.p |= C02_P_C;
    c02.p |= (c02.a & C02_P_N) | (c02.a == 0 ? C02_P_Z : 0);                        // The DOS's last instruction is PLA.
    if (flagsAddress != 0) {
        lowRAM[flagsAddress] = (lowRAM[flagsAddress] & ~FLAG_ACTIVE) | (DOSCountOpen() != 0 ? FLAG_ACTIVE : 0);
    }
    c02.pc = lowRAM[0x100 + (uint8_t)(c02.s + 1)] | (lowRAM[0x100 + (uint8_t)(c02.s + 2)] << 8);
    c02.s += 2;c02.pc++;
    if (dosJump != 0) {                                                             // M-E : it is called, and returns there.
        c02.pc--;
        lowRAM[0x100 + c02.s] = c02.pc >> 8;c02.s--;
        lowRAM[0x100 + c02.s] = c02.pc;c02.s--;
        c02.pc = dosJump;dosJump = 0;
    }
    return true;
}

// *******************************************************************************************
//
//                                      Turning it on
//
// *******************************************************************************************

/**
 * @brief      Put the STPs in the ROM, or put back what was there, and find the KERNAL's two bytes : from
 *             the code of READST (LDA status), and SECOND (BIT flags).
 */
static void _Patch(bool on) {
    static uint8_t saved[MCIOUT * 3 + 1];
    static bool patched = false;
    uint8_t *table = X16GetROM(DOS_BANK),*kernal = X16GetROM(0);
    if (patched) for (int i = 0;i <= MCIOUT;i++) if (table[i * 3] == 0xDB) table[i * 3] = saved[i];
    patched = false;
    if (!on || table[0] != 0x4C || table[INITIALISE * 3] != 0x4C || table[MCIOUT * 3] != 0x4C) return; // Not a ROM with it
    for (int i = 0;i <= MCIOUT;i++) {
        saved[i] = table[i * 3];
        if (i <= TALK || i >= INITIALISE) table[i * 3] = 0xDB;
    }
    patched = true;
    const uint8_t *readst = kernal + ((kernal[0x3FB8] | (kernal[0x3FB9] << 8)) & 0x3FFF);
    const uint8_t *second = kernal + ((kernal[0x3F94] | (kernal[0x3F95] << 8)) & 0x3FFF);
    statusAddress = (readst[0] == 0xAD) ? readst[1] | (readst[2] << 8) : 0;
    flagsAddress = (second[0] == 0x2C) ? second[1] | (second[2] << 8) : 0;
    if (statusAddress >= 0x9F00) statusAddress = 0;
    if (flagsAddress >= 0x9F00) flagsAddress = 0;
}

/**
 * @brief      Use the shared directory, or not (the ROM's DOS, and an SD card image). Reset after this.
 */
void X16SetShared(bool on) {
    if (on && !ready && !(ready = DOSFilesInitialise())) on = false;
    enabled = on;
    if (on && X16GetSharedDirectory()[0] != '\0') {
        char name[DOS_PATH];
        strcpy(name,X16GetSharedDirectory());
        FSCreateDirectory(name);
    }
    DOSReset();
}

bool X16IsShared(void) { return enabled; }

/**
 * @brief      The machine has been reset, or has another ROM.
 */
void DOSReset(void) {
    _CloseAll();
    DOSNamesReset();
    dosUnit = 8;dosJump = 0;dosReadOnly = false;changed = true;
    _Patch(enabled);
}
