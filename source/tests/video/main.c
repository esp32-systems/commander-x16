// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      main.c
//      Purpose :   Random screens, drawn by VERA's quick drawing and by a slow model, and compared.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      make emulator && ../../../build/video        (or make upload, and the log)
//

#include "x16.h"
#include "vera_module.h"
#include "vera_draw.h"
#include "x16_video.h"
#include "model.h"
#include <string.h>
#include <stdlib.h>

#ifdef RUNTIME
#define SCREENS     (4000)
#else
#define SCREENS     (400)
#endif
#define LINES       (12)                                                            // Of each

static uint32_t seed = 1;
static int _Random(int n) {
    seed ^= seed << 13;seed ^= seed >> 17;seed ^= seed << 5;
    return (seed >> 8) % n;
}

/**
 * @brief      A random screen.
 *
 * @param[in]  kind  Layer 0's kind : every depth, bitmap or not, and T256C
 */
static void _MakeScreen(VERADISPLAY *d,int kind) {
    for (int i = 0;i < 2;i++) {
        VERALAYER *l = &d->layer[i];
        l->config = ((i == 0) ? kind & 15 : _Random(16)) | (_Random(16) << 4);
        l->mapBase = _Random(256);l->tileBase = _Random(256);
        l->hScroll = _Random(4096);l->vScroll = _Random(4096);
        if (_Random(4) == 0) l->hScroll &= 0xF0;
    }
    d->video = 1 | (_Random(8) << 4);
    const int near = _Random(480);                                                  // Sprites close together, sometimes
    for (int i = 0;i < 128;i++) {
        for (int j = 0;j < 8;j++) VERAPoke(VERA_SPRITES + i * 8 + j,_Random(256));
        if (_Random(3) == 0) VERAPoke(VERA_SPRITES + i * 8 + 6,_Random(256) & ~0x0C);
        if (_Random(2) == 0) {
            const int y = near + _Random(64);
            VERAPoke(VERA_SPRITES + i * 8 + 4,y);VERAPoke(VERA_SPRITES + i * 8 + 5,y >> 8);
        }
    }
}

int MAINPROGRAM(void) {
    static uint8_t right[640];
    VERADISPLAY d;
    int wrong = 0,lines = 0;
    if (!X16Initialise()) { LOG("Not enough memory");return 1; }
    memset(&d,0,sizeof(d));
    for (int i = 0;i < VERA_PSG;i++) VERAPoke(i,(_Random(3) == 0) ? 0 : (_Random(3) == 0) ? _Random(16) : _Random(256));
    for (int s = 0;s < SCREENS && wrong < 5;s++) {
        _MakeScreen(&d,s);
        #ifndef RUNTIME
        X16VideoFlush();                                  // The sprites are in the queue.
        #endif
        const int width = (_Random(3) + 1) * 320 > 640 ? 32 * (1 + _Random(20)) : (_Random(2) + 1) * 320;
        VERADrawStart(&d,width);
        for (int n = 0;n < LINES;n++) {
            const int y = _Random(480);
            const uint8_t *got = VERADrawLine(&d,y);
            ModelLine(vera.ram,&d,y,width,right);
            lines++;
            if (memcmp(got,right,width) == 0) continue;
            int x = 0;
            while (got[x] == right[x]) x++;
            wrong++;
            LOG("VIDEO wrong : screen %d line %d pixel %d of %d is %02X not %02X. video %02X, layers %02X %02X %02X %X, %02X %02X %02X %X",
                s,y,x,width,got[x],right[x],d.video,d.layer[0].config,d.layer[0].mapBase,d.layer[0].tileBase,d.layer[0].hScroll,
                d.layer[1].config,d.layer[1].mapBase,d.layer[1].tileBase,d.layer[1].hScroll);
            break;
        }
    }
    LOG("VIDEO %s : %d lines",wrong ? "FAILED" : "ok",lines);
    return wrong ? 1 : 0;
}
