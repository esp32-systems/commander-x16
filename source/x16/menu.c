// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      menu.c
//      Purpose :   The menu : resetting, programs, cards, cartridges, and the settings.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Print Screen opens it, over the X16's display, and the X16 stops (and is silent) while it is open.
//
//          Up, down                        Move
//          Return                          Do what is chosen, or change it
//          Left, right                     Change it
//          Print Screen or Escape          Close it
//
//      The keyboard's handler only puts keys in a queue. They are used by the task that runs the X16, so
//      nothing changes in the middle of a frame. (From the Spectrum Next emulator's next_menu.c.)
//

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "menu.h"
#include "input.h"
#include "x16_module.h"
#include "display_module.h"
#include "network_module.h"
#include "sound_module.h"
#include "storage_module.h"
#include "usb_keycodes.h"

#define COLUMNS         (40)                                                        // Characters across
#define ROWS            (26)                                                        // and down
#define FIRST_ROW       (2)                                                         // Of the items
#define VALUE_COLUMN    (24)                                                        // Where their values are
#define LIST_ROWS       (ROWS - FIRST_ROW - 2)                                      // Of the list of files
#define MAX_ENTRIES     (512)
#define SCALE           (3)                                                         // Pixel size
#define CELL_WIDTH      (6 * SCALE)                                                 // A character's size
#define CELL_HEIGHT     (8 * SCALE)
#define BOX_WIDTH       ((COLUMNS + 2) * CELL_WIDTH)                                // With a character's border
#define BOX_HEIGHT      ((ROWS + 2) * CELL_HEIGHT)
#define BOX_X           ((DSP_WIDTH - BOX_WIDTH) / 2)
#define BOX_Y           ((DSP_HEIGHT - BOX_HEIGHT) / 2)
#define KEYS            (16)                                                        // In the queue, a power of 2

#define COLOUR_BORDER   (0x404040)
#define COLOUR_PAPER    (0x101018)
#define COLOUR_INK      (0xFFFFFF)
#define COLOUR_TITLE    (0xFFD800)
#define COLOUR_OTHER    (0x808080)

typedef struct {
    const char *name;                                                               // NULL for a gap
    void (*value)(char *buffer,int size);                                           // What it is now, or NULL
    void (*change)(int direction);                                                  // Left (-1) or right (1), or NULL
    void (*choose)(void);                                                           // Return, or NULL : the same as right
} ITEM;

typedef struct {
    char name[FS_MAXFILENAMESIZE+1];
    bool isDirectory;
    bool isOther;                                                                   // Not one that this can use
} ENTRY;

enum { PROGRAM,CARD,CARTRIDGE,DIRECTORY };                                           // What a list is for

static bool open = false;
static bool changed = false;                                                        // It needs drawing.
static bool settingsChanged = false;                                                // They need saving.
static bool wasPaused = false;                                                      // Before it was opened
static NETSTATE networkState;                                                       // When it was last drawn
static int selected = 0;
static uint8_t keyQueue[KEYS];                                                      // From the keyboard's handler
static uint32_t keysIn = 0,keysOut = 0;
static bool browsing = false;                                                       // Choosing a file
static int browsingFor = PROGRAM;
static ENTRY *entries = NULL;                                                       // What is in the directory
static int entryCount,entry,top;                                                    // How many, the one chosen, the first shown
static char directory[FS_MAXFILENAMESIZE+1] = "";                                   // Where it is looking
static char message[COLUMNS+1] = "";                                                // Said until the next key
static char text[ROWS][COLUMNS+1];                                                  // What is shown
static char shown[ROWS][COLUMNS];                                                   // What is on the display already
static uint8_t shownLit[ROWS];                                                         // and the row that is chosen
static bool drawBox = true;                                                         // None of it is
static int newSize = 1;                                                             // Of a new card, in cardSizes

/**
 * @brief      A list that would start at the top of the storage starts in the computer's own directory, if there is one.
 */
static void _StartAtHome(void) {
    FSOBJECTINFO info;
    if (strcmp(directory,"/") == 0 && FSStatus("/software/commander-x16",&info) >= 0 && info.isDirectory) strcpy(directory,"/software/commander-x16");
}

static const int cardSizes[] = { 64,128,256,512,1024,2047 };                        // MB

#define SIZES           ((int)(sizeof(cardSizes) / sizeof(cardSizes[0])))

static void _Open(void);
static void _Close(void);

// *******************************************************************************************
//
//                                      What it can do
//
// *******************************************************************************************

static void _Say(const char *format,...) {
    va_list args;
    va_start(args,format);
    vsnprintf(message,sizeof(message),format,args);
    va_end(args);
}

static void _HardReset(void) { _Close();X16Reset(true); }
static void _SoftReset(void) { _Close();X16Reset(false); }
static void _NMI(void) { _Close();X16PressNMI(); }

static void _Speed(char *buffer,int size) {
    const int speed = X16GetSpeed();
    if (speed > 1) snprintf(buffer,size,"%d times",speed);                          // (-speed or control.py)
    else snprintf(buffer,size,"%s",(speed == 0) ? "Flat out" : "Normal");
}

static void _ChangeSpeed(int direction) { X16SetSpeed(X16GetSpeed() == 1 ? 0 : 1); }

static void _Volume(char *buffer,int size) { snprintf(buffer,size,"%d%%",SETGetVolume()); }
static void _ChangeVolume(int direction) { SETSetVolume((SETGetVolume() / 10 * 10 + direction * 10 + 110) % 110); }

static void _Memory(char *buffer,int size) { snprintf(buffer,size,"%s",X16GetMemory() == 64 ? "512K" : "2MB"); }

static void _CPU(char *buffer,int size) { snprintf(buffer,size,"%s",X16GetC816() ? "65C816" : "65C02"); }

static void _ChangeCPU(int direction) {
    X16SetC816(!X16GetC816());
    if (X16GetC816() != X16IsC816()) _Say("Reset it now");
}

static void _ChangeMemory(int direction) {
    X16SetMemory(X16GetMemory() == 64 ? 256 : 64);
    _Say("Reset it now");
}

//
//      The network : off, its address, or why it hasn't one. (It is redrawn if that changes.)
//
static void _Network(char *buffer,int size) {
    static const char *states[] = { "Off","Not working","No cable","No address yet" };
    networkState = NETGetState();
    snprintf(buffer,size,"%s",(networkState == NET_READY) ? NETGetAddress() : states[networkState]);
}

static void _ChangeNetwork(int direction) { NETSetOn(!NETIsOn()); }

static void _Zone(char *buffer,int size) { snprintf(buffer,size,"%s",NETGetZoneName()); }
static void _ChangeZone(int direction) { NETSetZone((NETGetZone() + direction + NET_ZONES) % NET_ZONES); }

static void _Picture(char *buffer,int size) { snprintf(buffer,size,"%s",X16IsScaled() ? "Whole display" : "640 x 480"); }
static void _ChangePicture(int direction) { X16SetScaled(!X16IsScaled());drawBox = true; }

static void _Pads(char *buffer,int size) { snprintf(buffer,size,"Pad %d",INPGetFirstPad() + 1); }
static void _ChangePads(int direction) { INPSetFirstPad((INPGetFirstPad() + direction + X16_PADS) % X16_PADS); }

//
//      Device 8 : a directory of the storage, or an SD card's image. A change needs a reset, so that the
//      ROM finds it.
//
static const char *_Last(const char *name) {                                        // Without its directory
    const char *slash = strrchr(name,'/');
    return (slash == NULL || slash[1] == '\0') ? name : slash + 1;
}

static void _Device(char *buffer,int size) { snprintf(buffer,size,"%s",X16IsShared() ? "Files" : "SD card"); }

static void _ChangeDevice(int direction) {
    if (X16IsShared() && X16GetCard()[0] == '\0') { _Say("Choose a card first");return; }
    X16SetShared(!X16IsShared());
    _Say("Reset it now");
}

static void _Directory(char *buffer,int size) {
    const char *name = X16GetSharedDirectory();
    snprintf(buffer,size,"%s",name[0] == '\0' ? "/" : name);
}

static void _Card(char *buffer,int size) { snprintf(buffer,size,"%s",X16GetCard()[0] == '\0' ? "None" : _Last(X16GetCard())); }
static void _Cartridge(char *buffer,int size) { snprintf(buffer,size,"%s",X16GetCartridge()[0] == '\0' ? "None" : _Last(X16GetCartridge())); }

//
//      A new card : an empty image, with the first name that isn't used, where the files are.
//
static void _NewSize(char *buffer,int size) { snprintf(buffer,size,"%dMB",cardSizes[newSize]); }
static void _ChangeNewSize(int direction) { newSize = (newSize + direction + SIZES) % SIZES; }

static void _NewCard(void) {
    char name[FS_MAXFILENAMESIZE+1];
    const char *where = X16GetSharedDirectory();
    if (strlen(where) + 12 > FS_MAXFILENAMESIZE) { _Say("The directory's name is too long");return; }
    for (int n = 1;n < 100;n++) {
        FSOBJECTINFO info;
        snprintf(name,sizeof(name),"%s/card%d.img",strcmp(where,"/") == 0 ? "" : where,n);
        if (FSStatus(name,&info) == 0) continue;
        const int error = X16NewCard(name,cardSizes[newSize]);
        if (error != 0 || !X16InsertCard(name)) { _Say("It can't be made (%d)",error);return; }
        X16SetShared(false);settingsChanged = true;
        _HardReset();
        return;
    }
    _Say("There are too many");
}

static void _Browse(int what);
static void _BrowseProgram(void) { _Browse(PROGRAM); }
static void _BrowseCard(void) { _Browse(CARD); }
static void _BrowseCartridge(void) { _Browse(CARTRIDGE); }
static void _BrowseDirectory(void) { _Browse(DIRECTORY); }

static const ITEM items[] = {
    { "Reset",NULL,NULL,_HardReset },
    { "Reset button",NULL,NULL,_SoftReset },
    { "NMI button",NULL,NULL,_NMI },
    { NULL,NULL,NULL,NULL },
    { "Load a program",NULL,NULL,_BrowseProgram },
    { "Cartridge",_Cartridge,NULL,_BrowseCartridge },
    { NULL,NULL,NULL,NULL },
    { "Device 8",_Device,_ChangeDevice,NULL },
    { "Files' directory",_Directory,NULL,_BrowseDirectory },
    { "SD card",_Card,NULL,_BrowseCard },
    { "Make a new card",_NewSize,_ChangeNewSize,_NewCard },
    { NULL,NULL,NULL,NULL },
    { "Processor",_CPU,_ChangeCPU,NULL },
    { "Memory",_Memory,_ChangeMemory,NULL },
    { "Speed",_Speed,_ChangeSpeed,NULL },
    { "Picture",_Picture,_ChangePicture,NULL },
    { "Player 1",_Pads,_ChangePads,NULL },
    { "Volume",_Volume,_ChangeVolume,NULL },
    { "Network",_Network,_ChangeNetwork,NULL },
    { "Time zone",_Zone,_ChangeZone,NULL },
    { NULL,NULL,NULL,NULL },
    { "Close",NULL,NULL,_Close }
};

#define ITEMS           ((int)(sizeof(items) / sizeof(ITEM)))

// *******************************************************************************************
//
//                                       Choosing a file
//
// *******************************************************************************************

//
//      It lists the directories, and the files of the right types ; for a card or cartridge "(none)" as
//      well, and for a directory "(this one)". All but a program's reset the X16, to start with it.
//
static int _Compare(const void *a,const void *b) {
    const ENTRY *ea = a,*eb = b;
    if (ea->isDirectory != eb->isDirectory) return ea->isDirectory ? -1 : 1;
    if (ea->isOther != eb->isOther) return ea->isOther ? 1 : -1;
    return strcasecmp(ea->name,eb->name);
}

static bool _IsWanted(const char *name) {
    static const char *types[][4] = { { ".prg",NULL },{ ".img",".mmc",NULL },{ ".crt",".rom",".bin",NULL },{ NULL } };
    const char *type = strrchr(name,'.');
    if (type == NULL) return false;
    for (const char **t = types[browsingFor];*t != NULL;t++) if (strcasecmp(type,*t) == 0) return true;
    return false;
}

static void _AddEntry(const char *name,bool isDirectory) {
    strcpy(entries[entryCount].name,name);
    entries[entryCount].isOther = false;entries[entryCount++].isDirectory = isDirectory;
}

/**
 * @brief      Add what is in the directory. All of it is shown, so that one with nothing for this in it doesn't look
 *             empty. What can't be used is grey, after the rest, and doesn't take the last quarter of the room.
 */
static void _AddFound(const char *name,bool isDirectory,bool isWanted) {
    if (!isDirectory && !isWanted && entryCount >= MAX_ENTRIES * 3 / 4) return;
    _AddEntry(name,isDirectory);
    entries[entryCount - 1].isOther = !isDirectory && !isWanted;
}

static void _ReadDirectory(void) {
    entryCount = entry = top = 0;
    if (browsingFor == CARD || browsingFor == CARTRIDGE) _AddEntry("(none)",false);
    if (browsingFor == DIRECTORY) _AddEntry("(this one)",false);
    if (strcmp(directory,"/") != 0) _AddEntry("..",true);
    int first = entryCount;
    int32_t h = FSOpenDirectory(directory);
    if (h < 0) return;
    FSOBJECTINFO info;
    int32_t e;
    while (entryCount < MAX_ENTRIES && ((e = FSReadDirectory(h,&info)) == 0 || e == FSERR_BADNAME)) {
        if (e != 0 || info.name[0] == '.' || info.isHidden) continue;
        _AddFound(info.name,info.isDirectory,_IsWanted(info.name));
    }
    FSCloseDirectory(h);
    qsort(entries + first,entryCount - first,sizeof(ENTRY),_Compare);
}

static void _Browse(int what) {
    if (!STGIsAvailable()) { _Say("There is no storage");return; }
    if (entries == NULL) entries = malloc(sizeof(ENTRY) * MAX_ENTRIES);
    if (entries == NULL) { _Say("There is no memory for it");return; }
    if (directory[0] == '\0') {                                                      // It starts at the X16's files.
        const char *shared = X16GetSharedDirectory();
        snprintf(directory,sizeof(directory),"%s%s",shared[0] == '/' ? "" : "/",shared);
    }
    _StartAtHome();
    browsing = true;browsingFor = what;
    _ReadDirectory();
}

/**
 * @brief      Load a program, once the X16 has been reset, and run it. If it is in the files' directory, or one
 *             inside, that is what device 8 has, as it may load others.
 */
static bool _LoadProgram(const char *name) {
    char where[FS_MAXFILENAMESIZE+1];
    const int32_t h = FSOpenMode((char *)name,FSMODE_READ);
    const int32_t size = (h < 0) ? -1 : FSSize(h);
    uint8_t *data = (size < 3 || size > 0x10002) ? NULL : malloc(size);
    const bool ok = data != NULL && FSRead(h,data,size) == size;
    if (h >= 0) FSClose(h);
    if (!ok) { free(data);return false; }
    const char *shared = X16GetSharedDirectory();
    const int length = strcmp(shared,"/") == 0 ? 0 : strlen(shared);
    if (X16IsShared() && strncmp(directory,shared,length) == 0 && (directory[length] == '/' || directory[length] == '\0')) {
        strcpy(where,directory);
        X16SetSharedDirectory(where);X16SetShared(true);
    }
    _HardReset();
    X16StartProgram(data,size,true);
    return true;
}

/**
 * @brief      Return, on the list.
 */
static void _ChooseEntry(void) {
    if (entryCount == 0) return;
    ENTRY *e = &entries[entry];
    if (e->isOther) { _Say("That file can't be used here");return; }
    char name[FS_MAXFILENAMESIZE+1];
    if (e->isDirectory && strcmp(e->name,"..") == 0) {                              // Up a directory
        char *slash = strrchr(directory,'/');
        slash[slash == directory ? 1 : 0] = '\0';
        _ReadDirectory();
        return;
    }
    if (strlen(directory) + strlen(e->name) + 1 > FS_MAXFILENAMESIZE) { _Say("The name is too long");return; }
    strcpy(name,directory);
    if (name[1] != '\0') strcat(name,"/");
    strcat(name,e->name);
    if (e->isDirectory) { strcpy(directory,name);_ReadDirectory();return; }         // Into one
    const bool none = strcmp(e->name,"(none)") == 0;
    switch (browsingFor) {
        case PROGRAM:
            if (!_LoadProgram(name)) _Say("It can't be loaded");
            return;
        case CARD:
            if (none) { X16SetShared(true);X16EjectCard(); }
            else if (X16InsertCard(name)) X16SetShared(false);
            else { _Say("It can't be opened");return; }
            break;
        case CARTRIDGE:
            if (none) X16RemoveCartridge();
            else if (!X16InsertCartridge(name)) { _Say("It can't be used");return; }
            break;
        case DIRECTORY:
            X16SetSharedDirectory(directory);X16SetShared(true);
            break;
    }
    settingsChanged = true;
    _HardReset();
}

// *******************************************************************************************
//
//                                         Drawing
//
// *******************************************************************************************

static void _Print(int row,int column,const char *s) {
    for (;*s != '\0' && column < COLUMNS;column++) text[row][column] = *s++;
}

/**
 * @brief      Draw a character on the frame buffer.
 */
static void _DrawCharacter(uint8_t *fb,int column,int row,uint8_t c,uint32_t ink,uint32_t paper) {
    uint8_t *start = fb + (BOX_Y + (row + 1) * CELL_HEIGHT) * DSP_STRIDE + (BOX_X + (column + 1) * CELL_WIDTH) * DSP_BYTES_PER_PIXEL;
    const uint8_t *glyph = commonFont + ((c < 0x20 || c > 0x7E ? '?' : c) - 0x20) * 5;
    for (int line = 0;line < CELL_HEIGHT;line++) {
        uint8_t *p = start + line * DSP_STRIDE;
        for (int i = 0;i < CELL_WIDTH;i++) {
            const bool on = i / SCALE < 5 && (glyph[i / SCALE] & (1 << (line / SCALE)));
            const uint32_t colour = on ? ink : paper;
            *p++ = colour;*p++ = colour >> 8;*p++ = colour >> 16;
        }
    }
}

/**
 * @brief      Is a row of the list a file that can't be used ?
 */
static bool _IsOther(int row) {
    const int i = top + row - FIRST_ROW;
    return browsing && row >= FIRST_ROW && row < FIRST_ROW + LIST_ROWS && i < entryCount && entries[i].isOther;
}

/**
 * @brief      Work out what is shown, and draw it.
 */
static void _Draw(void) {
    static const char *titles[] = { "Load a program","SD card","Cartridge","Files' directory" };
    const char *title = browsing ? titles[browsingFor] : "Commander X16";
    memset(text,' ',sizeof(text));
    for (int row = 0;row < ROWS;row++) text[row][COLUMNS] = '\0';
    _Print(0,(COLUMNS - (int)strlen(title)) / 2,title);
    if (browsing) {
        _Print(1,0,directory);
        if (entry < top) top = entry;
        if (entry >= top + LIST_ROWS) top = entry - LIST_ROWS + 1;
        for (int i = 0;i < LIST_ROWS && top + i < entryCount;i++) {
            _Print(FIRST_ROW + i,1,entries[top + i].name);
            int length = strlen(entries[top + i].name);
            if (entries[top + i].isDirectory) _Print(FIRST_ROW + i,length + 1,"/");
        }
        if (entryCount == 0) _Print(FIRST_ROW,1,"Nothing here");
    }
    for (int i = 0;i < ITEMS && !browsing;i++) {
        if (items[i].name == NULL) continue;
        _Print(FIRST_ROW + i,1,items[i].name);
        if (items[i].value != NULL) {
            char value[COLUMNS+1];
            items[i].value(value,sizeof(value));
            int column = COLUMNS - (int)strlen(value),first = strlen(items[i].name) + 2;
            if (column > VALUE_COLUMN) column = VALUE_COLUMN;                       // A long one starts further left
            _Print(FIRST_ROW + i,column < first ? first : column,value);
        }
    }
    _Print(ROWS - 2,(COLUMNS - (int)strlen(message)) / 2,message);
    _Print(ROWS - 1,0,browsing ? "RETURN chooses, ESC goes back" : "RETURN or arrows change, ESC closes");

    uint8_t *fb = DSPGetFrameBuffer();
    if (fb == NULL) return;
    if (drawBox) DSPFillRect(BOX_X,BOX_Y,BOX_WIDTH,BOX_HEIGHT,COLOUR_BORDER);
    for (int row = 0;row < ROWS;row++) {                                            // Only what has changed, or it flashes
        const bool lit = row == FIRST_ROW + (browsing ? entry - top : selected);
        const bool isOther = _IsOther(row);
        const uint8_t look = lit | (isOther << 1);
        if (!drawBox && look == shownLit[row] && memcmp(shown[row],text[row],COLUMNS) == 0) continue;
        memcpy(shown[row],text[row],COLUMNS);shownLit[row] = look;
        const uint32_t ink = isOther ? COLOUR_OTHER : lit ? COLOUR_PAPER : (row == 0) ? COLOUR_TITLE : COLOUR_INK,paper = lit ? COLOUR_INK : COLOUR_PAPER;
        for (int column = 0;column < COLUMNS;column++) _DrawCharacter(fb,column,row,text[row][column],ink,paper);
        if (!drawBox) DSPFlush(BOX_Y + (row + 1) * CELL_HEIGHT,CELL_HEIGHT);
    }
    if (drawBox) DSPFlush(BOX_Y,BOX_HEIGHT);
    drawBox = false;
}

// *******************************************************************************************
//
//                              Opening, closing, and its keys
//
// *******************************************************************************************

static void _Open(void) {
    if (open) return;
    open = changed = drawBox = true;browsing = false;selected = 0;message[0] = '\0';
    wasPaused = X16IsPaused();
    X16Pause(true);
}

static void _Close(void) {
    if (!open) return;
    open = browsing = false;
    if (settingsChanged && !SETSave()) LOG("Can't save the settings");
    settingsChanged = false;
    X16Pause(wasPaused);
    if (!X16IsScaled() && DSPGetFrameBuffer() != NULL) {                            // The box is larger than the picture.
        DSPFillRect(BOX_X,BOX_Y,BOX_WIDTH,BOX_HEIGHT,0);
        DSPFlush(BOX_Y,BOX_HEIGHT);
    }
    X16DrawNextFrame();                                                             // (All of it)
}

/**
 * @brief      A key, when the list of files is shown.
 */
static void _BrowseKey(uint8_t code) {
    switch (code) {
        case KEY_UP:        entry--;break;
        case KEY_DOWN:      entry++;break;
        case KEY_PAGEUP:    entry -= LIST_ROWS;break;
        case KEY_PAGEDOWN:  entry += LIST_ROWS;break;
        case KEY_ENTER: case KEY_KPENTER: _ChooseEntry();break;
        case KEY_ESC:       browsing = false;break;
        default:
            if (code >= KEY_A && code <= KEY_Z) for (int i = 1;i <= entryCount;i++) { // The first name with that letter, or the next
                const int e = (entry + i) % entryCount;
                if ((entries[e].name[0] | 0x20) == code - KEY_A + 'a') { entry = e;break; }
            }
    }
    if (entry >= entryCount) entry = entryCount - 1;
    if (entry < 0) entry = 0;
}

/**
 * @brief      A key, when the menu is.
 */
static void _MenuKey(uint8_t code) {
    const ITEM *item = &items[selected];
    int direction = (code == KEY_LEFT) ? -1 : 1;
    switch (code) {
        case KEY_UP: case KEY_DOWN:                                                 // Past any gap, and round
            direction = (code == KEY_UP) ? ITEMS - 1 : 1;
            do { selected = (selected + direction) % ITEMS; } while (items[selected].name == NULL);
            break;
        case KEY_ENTER: case KEY_KPENTER:
            if (item->choose != NULL) { item->choose();break; }
            // Fall through : the same as right
            __attribute__((fallthrough));
        case KEY_LEFT: case KEY_RIGHT:
            if (item->change != NULL) { item->change(direction);settingsChanged = true; }
            break;
        case KEY_ESC:
            _Close();break;
    }
}

/**
 * @brief      Use any keys pressed, and draw it if it has changed. Call it all the time.
 *
 * @return     true if it is open, so the X16 is stopped.
 */
bool MENUpdate(void) {
    while (keysOut != __atomic_load_n(&keysIn,__ATOMIC_ACQUIRE)) {
        const uint8_t code = keyQueue[keysOut++ % KEYS];
        if (code == KEY_SYSRQ) { if (open) _Close(); else _Open(); }
        else if (open) {
            changed = true;message[0] = '\0';
            if (browsing) _BrowseKey(code); else _MenuKey(code);
        }
    }
    if (open && !browsing && NETGetState() != networkState) changed = true;
    if (open && changed) { changed = false;_Draw(); }
    return open;
}

/**
 * @brief      A key has been pressed (in the keyboard's handler).
 *
 * @param[in]  code  Its USB code
 *
 * @return     true if it is for the menu, and the X16 shouldn't have it.
 */
bool MENKey(uint8_t code) {
    if (!open && code != KEY_SYSRQ) return false;
    keyQueue[keysIn % KEYS] = code;
    __atomic_store_n(&keysIn,keysIn + 1,__ATOMIC_RELEASE);
    return true;
}
