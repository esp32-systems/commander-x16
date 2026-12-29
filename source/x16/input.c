// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      input.c
//      Purpose :   The keys the emulator keeps for itself, the pads, and the mouse.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include "x16.h"
#include "input.h"
#include "menu.h"
#ifdef CPU_DEBUGGER
#include "c02_debugger.h"
#endif

#define KEY_ESCAPE      (0x29)                                                      // USB codes
#define KEY_PRINT       (0x46)
#define KEY_F12         (0x45)

#define ANY_CTRL        (0x11)                                                      // Modifiers' bits
#define ANY_ALT         (0x44)

static volatile bool resetWanted = false,turboWanted = false;

/**
 * @brief      A key has gone down or up (this is called from the keyboard's task). Print Screen is
 *             the menu, or with Ctrl and Alt the X16's NMI. Ctrl-Escape resets, and Ctrl-F12 is turbo.
 */
static void _KeyChanged(uint8_t usbCode,uint8_t modifiers,bool isDown) {
    const bool ctrl = (modifiers & ANY_CTRL) != 0,alt = (modifiers & ANY_ALT) != 0;
    if (isDown && usbCode == KEY_ESCAPE && ctrl) { resetWanted = true;return; }
    if (isDown && !(usbCode == KEY_PRINT && ctrl && alt) && MENKey(usbCode)) return;
    #ifdef CPU_DEBUGGER
    if (isDown) DBGKeyPressed(usbCode);
    if (isDown && DBGIsStopped()) return;                                           // They are the debugger's.
    #endif
    if (isDown && usbCode == KEY_F12 && ctrl) { turboWanted = true;return; }
    X16KeyChanged(usbCode,modifiers,isDown);
}

void INPInitialise(void) { KBDSetKeyHandler(_KeyChanged); }

static int firstPad = 0;                                                            // The one that is player 1

void INPSetFirstPad(int n) { firstPad = n; }
int INPGetFirstPad(void) { return firstPad; }

static bool _Take(volatile bool *wanted) {
    const bool was = *wanted;
    if (was) *wanted = false;
    return was;
}

bool INPResetWanted(void) { return _Take(&resetWanted); }
bool INPTurboWanted(void) { return _Take(&turboWanted); }

/**
 * @brief      A pad's buttons, as the X16 has them. (The ROM makes one of the keyboard itself, so the
 *             keyboard isn't one here.)
 */
static int _Pad(const HIDGAMEPAD *p) {
    if (p == NULL || !p->connected) return -1;
    return (p->b ? X16_PAD_B : 0) | (p->y ? X16_PAD_Y : 0) | (p->a ? X16_PAD_A : 0) | (p->x ? X16_PAD_X : 0) |
           ((p->buttons & HIDPAD_VIEW) ? X16_PAD_SELECT : 0) | ((p->buttons & HIDPAD_MENU) ? X16_PAD_START : 0) |
           ((p->buttons & HIDPAD_LB) ? X16_PAD_L : 0) | ((p->buttons & HIDPAD_RB) ? X16_PAD_R : 0) |
           ((p->dy < 0) ? X16_PAD_UP : 0) | ((p->dy > 0) ? X16_PAD_DOWN : 0) |
           ((p->dx < 0) ? X16_PAD_LEFT : 0) | ((p->dx > 0) ? X16_PAD_RIGHT : 0);
}

/**
 * @brief      Look at the pads and the mouse. Once a frame.
 */
void INPUpdate(void) {
    static int32_t lastX,lastY,lastWheel,lastButtons;
    static bool wasMouse = false;
    for (int i = 0;i < X16_PADS;i++) X16SetPad(i,_Pad(HIDReadGamepad((i + firstPad) % X16_PADS)));
    int32_t x,y,buttons;
    if (!HIDGetMouseMovement(&x,&y)) return;
    const int32_t wheel = HIDGetMouseWheel();
    HIDGetMouseStatus(NULL,NULL,&buttons);
    buttons = (buttons & 1) | ((buttons & 4) >> 1) | ((buttons & 2) << 1);      // Here 2 is the right one, and 4 the middle one.
    if (wasMouse && (x != lastX || y != lastY || wheel != lastWheel || buttons != lastButtons)) {
        X16MouseMoved(x - lastX,y - lastY,wheel - lastWheel,buttons);
    }
    wasMouse = true;
    lastX = x;lastY = y;lastWheel = wheel;lastButtons = buttons;
}
