// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      x16_video.c
//      Purpose :   The picture : queueing it as the machine runs, and putting it on the display.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      At the end of each line that is shown, it is queued with a copy of VERA's registers. On the
//      board core 1 draws it, while the CPU carries on. The PC draws it at once. Writes to colours and
//      sprites are queued too, to be done between the same two lines. Video RAM itself is shared :
//      a change to it while the drawing is behind may be seen a little early.
//
//      The display is 1280 x 720, and the picture is 960 x 720 in the middle. At 320 x 240 each pixel
//      is 3 x 3, exactly. Anything else is made as 640 x 480, and x16_scaler.c does the rest.
//

#include <string.h>
#include <stdlib.h>
#include "x16_local.h"
#include "x16_video.h"
#include "vera_draw.h"
#include "display_module.h"
#ifndef RUNTIME
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#endif

#define LEFT            ((DSP_WIDTH - 960) / 2 * DSP_BYTES_PER_PIXEL)

typedef struct {
    uint32_t writesTo;                                                              // Do these before it
    int16_t line;                                                                   // -1 for none, only the writes
    VERADISPLAY d;
} VIDEOJOB;

static bool drawing = false,redraw = true;                                          // This frame is being drawn

void X16RedrawAll(void) { redraw = true; }

static bool scaled = true;                                                          // Or 640 x 480 in the middle

// *******************************************************************************************
//
//                                  Drawing (on core 1)
//
// *******************************************************************************************

static uint32_t *colours,*colours16;                                                // $RRGGBB, and 5, 6 and 5 bits (256 of them,
                                                                                    // then the same in the top halves)
static uint8_t paletteBytes[512];
static uint8_t *indices;                                                            // A line of 640
static uint16_t *columns;                                                           // Where each of them comes from

static bool low;                                                                    // 320 x 240, as nearly everything is
static bool whole;                                                                  // No border at the left or right
static bool straight;                                                               // 640 across
static int width,first,last,top,bottom,vScale;                                      // The part that isn't border
static bool showing;
static uint16_t *strip = NULL;

static void KEEPINRAM(_SetColour)(int n) {
    const int r = paletteBytes[n * 2 + 1] & 15,g = paletteBytes[n * 2] >> 4,b = paletteBytes[n * 2] & 15;
    colours[n] = ((r << 16) | (g << 8) | b) * 17;
    colours16[n] = ((r << 1 | r >> 3) << 11) | ((g << 2 | g >> 2) << 5) | (b << 1 | b >> 3);
    colours16[n + 256] = colours16[n] << 16;
}

/**
 * @brief      A write to a colour, or sprite memory.
 */
static void KEEPINRAM(_DoWrite)(uint32_t write) {
    const uint32_t address = write >> 8;
    if (address >= VERA_SPRITES) { VERADrawSprite(address,write);return; }
    paletteBytes[address - VERA_PALETTE] = write;
    _SetColour((address - VERA_PALETTE) >> 1);
}

/**
 * @brief      The first line of a frame : what kind of picture it is.
 */
static void _Start(const VERADISPLAY *d) {
    first = d->hStart << 2;last = d->hStop << 2;top = d->vStart << 1;bottom = d->vStop << 1;
    if (last > 640) last = 640;
    if (bottom > VERA_SHOWN) bottom = VERA_SHOWN;
    vScale = d->vScale;
    showing = (d->video & 3) != 0;
    whole = first == 0 && last == 640;                                              // The lines are : some may be border.
    low = showing && last > first && scaled && d->hScale == 64 && vScale == 64 && ((top | bottom) & 1) == 0;
    straight = showing && last > first && d->hScale == 128;
    int most = 0;
    for (int x = 0;x < 640;x++) {
        int from = (x < first) ? 0 : ((x - first) * d->hScale) >> 7;
        if (from > 639) from = 639;
        columns[x] = from;
        if (x < last && from > most) most = from;
    }
    width = (most + 32) & ~31;
    VERADrawStart(d,width);
}

/**
 * @brief      Put 320 pixels on three of the display's rows : 4 are 9 words.
 */
static void KEEPINRAM(_ShowLow)(const uint8_t *from,int y) {
    uint8_t *buffer = DSPRowBuffer();
    uint32_t *to = (uint32_t *)(buffer + LEFT);
    for (int i = 0;i < 80;i++,from += 4,to += 9) {
        const uint32_t a = colours[from[0]],b = colours[from[1]],c = colours[from[2]],d = colours[from[3]];
        to[0] = a | (a << 24);to[1] = (a >> 8) | (a << 16);to[2] = (a >> 16) | (b << 8);
        to[3] = b | (b << 24);to[4] = (b >> 8) | (c << 16);to[5] = (c >> 16) | (c << 8);
        to[6] = c | (d << 24);to[7] = (d >> 8) | (d << 16);to[8] = (d >> 16) | (d << 8);
    }
    DSPRowOutput(buffer,LEFT,960 * DSP_BYTES_PER_PIXEL,y * 3,3);
}

/**
 * @brief      A line of the scaler's strip.
 */
static void KEEPINRAM(_ToStrip)(uint32_t *to,const uint8_t *from) {
    const uint32_t *right = colours16,*left = colours16 + 256;                      // (All the reads, then all the lookups, so
    for (const uint32_t *end = to + 320;to != end;to += 4,from += 8) {              // that none waits for the one before.)
        const uint32_t a = from[0],b = from[1],c = from[2],d = from[3],e = from[4],f = from[5],g = from[6],h = from[7];
        const uint32_t *pa = right + a,*pb = left + b,*pc = right + c,*pd = left + d;
        const uint32_t *pe = right + e,*pf = left + f,*pg = right + g,*ph = left + h;
        const uint32_t va = *pa,vb = *pb,vc = *pc,vd = *pd,ve = *pe,vf = *pf,vg = *pg,vh = *ph;
        to[0] = va | vb;to[1] = vc | vd;to[2] = ve | vf;to[3] = vg | vh;
    }
}

/**
 * @brief      Put the border at both ends of a line that isn't stretched.
 *
 * @param[in]  shift  1 for a line of 320, or 0
 */
static const uint8_t *KEEPINRAM(_AddEnds)(const uint8_t *from,int colour,int shift) {
    if (whole) return from;
    const int left = first >> shift,right = last >> shift;
    memset(indices,colour,left);
    memcpy(indices + left,from,right - left);
    memset(indices + right,colour,(640 >> shift) - right);
    return indices;
}

/**
 * @brief      Draw a line, of 480.
 */
static void KEEPINRAM(_Do)(const VIDEOJOB *j) {
    const VERADISPLAY *d = &j->d;
    const int y = j->line;
    if (y < 0) return;
    if (y == 0) _Start(d);
    if (low) {
        if ((y & 1) != 0) return;
        const bool border = y < top || y >= bottom;
        if (border) memset(indices,d->border,320);
        _ShowLow(border ? indices : _AddEnds(VERADrawLine(d,(y - top) >> 1),d->border,1),y >> 1);
        return;
    }
    const int inStrip = y & (X16_STRIP - 1);
    if (inStrip == 0 || strip == NULL) strip = X16ScalerStrip();
    uint32_t *to = (uint32_t *)(strip + inStrip * 640);
    if (y < top || y >= bottom || !showing) {                                       // The border, or no picture
        memset(indices,showing ? d->border : 0,640);
        _ToStrip(to,indices);
    } else {
        const int source = ((y - top) * vScale) >> 7;
        const uint8_t *from = (source < 480) ? VERADrawLine(d,source) : indices;
        if (straight && source < 480) _ToStrip(to,_AddEnds(from,d->border,0));
        else {
            if (source >= 480) memset(indices,0,640);
            else for (int x = first;x < last;x++) indices[x] = from[columns[x]];
            for (int x = 0;x < first;x++) indices[x] = d->border;
            for (int x = last;x < 640;x++) indices[x] = d->border;
            _ToStrip(to,indices);
        }
    }
    if (inStrip == X16_STRIP - 1) { X16ScalerSend(y - inStrip);strip = NULL; }
}

static void *_Allocate(int size) {
    #ifdef RUNTIME
    return calloc(1,size);
    #else
    void *p = heap_caps_calloc(1,size,MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    if (p == NULL) LOG("Video : no room for %d",size);
    return p;
    #endif
}

static bool _DrawInitialise(void) {
    colours = _Allocate(256 * 4);colours16 = _Allocate(512 * 4);
    indices = _Allocate(640);columns = _Allocate(640 * 2);
    return colours && colours16 && indices && columns && VERADrawInitialise();
}

// *******************************************************************************************
//
//                                          The queue
//
// *******************************************************************************************

#ifdef RUNTIME

static VIDEOJOB only;

static bool _QueueInitialise(void) { return X16ScalerInitialise(); }
static VIDEOJOB *_NextJob(void) { return &only; }
static void _Queue(void) { _Do(&only); }
bool X16VideoReady(void) { return true; }
uint8_t *X16FrameBuffer(void) { return DSPGetFrameBuffer(); }

void X16VideoFlush(void) { }

void VERAVideoWrite(uint32_t address,uint8_t data) { vera.changed = true;_DoWrite(address << 8 | data); }
void VERAVideoMoving(void) { }

#else

#define JOBS            (512)                                                       // More than a frame's (a power of 2)
#define WRITES          (4096)
#define WAKE_AT         (8)                                                         // Waking the task costs more than queueing.
#define VIDEO_CORE      (1)
#define VIDEO_PRIORITY  (3)                                                         // Below the sound's and USB's

static VIDEOJOB *jobs;
static uint32_t *writes;                                                            // Address and data
static uint32_t written = 0,applied = 0,added = 0,taken = 0;                        // Ever
static bool sleeping = false;
static TaskHandle_t task = NULL;
static volatile int started = 0;                                                    // 1 if it did, -1 if not
static uint8_t *frameBuffer = NULL;

#define GET(v)      __atomic_load_n(&(v),__ATOMIC_SEQ_CST)
#define SET(v,n)    __atomic_store_n(&(v),n,__ATOMIC_SEQ_CST)

static void KEEPINRAM(_Task)(void *arg) {
    started = X16ScalerInitialise() ? 1 : -1;
    if (started < 0) LOG("Video : no scaler");
    while (true) {
        while (taken != GET(added)) {
            const VIDEOJOB *j = &jobs[taken % JOBS];
            while (applied != j->writesTo) { _DoWrite(writes[applied % WRITES]);SET(applied,applied + 1); }
            _Do(j);
            SET(taken,taken + 1);
        }
        SET(sleeping,true);                                                         // None : sleep, unless one came just now
        if (taken == GET(added)) ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        SET(sleeping,false);
    }
}

static VIDEOJOB *KEEPINRAM(_NextJob)(void) {
    while (added - GET(taken) >= JOBS) { }
    return &jobs[added % JOBS];
}

static void KEEPINRAM(_Wake)(void) { if (GET(sleeping)) xTaskNotifyGive(task); }

static void KEEPINRAM(_Queue)(void) {
    VIDEOJOB *j = &jobs[added % JOBS];
    const bool now = j->line < 0 || j->line == VERA_SHOWN - 1;
    j->writesTo = written;
    SET(added,added + 1);
    if (now || added - GET(taken) >= WAKE_AT) _Wake();
}

/**
 * @brief      Queue a write to a colour, or sprite memory.
 */
void KEEPINRAM(VERAVideoWrite)(uint32_t address,uint8_t data) {
    vera.changed = true;
    const uint32_t waiting = written - GET(applied);
    if (waiting >= WRITES / 2 && (waiting >= WRITES || (written & 255) == 0)) {     // Have some done before it is full.
        _NextJob()->line = -1;_Queue();
        while (written - GET(applied) >= WRITES) { }
    }
    writes[written % WRITES] = address << 8 | data;
    written++;
}

/**
 * @brief      A layer is going to be moved to another screen. Programs with two then clear the old one at once, so
 *             have the lines before this drawn first. But only while there is time to spare : the machine is never
 *             made late.
 */
void VERAVideoMoving(void) {
    if (added == GET(taken)) return;
    const uint64_t until = X16TimeOf(x16.now),start = COMClockMicroseconds();
    uint64_t now = start;
    _Wake();
    while (added != GET(taken) && now < until) now = COMClockMicroseconds();
    X16CountWait(now - start);
}

bool KEEPINRAM(X16VideoReady)(void) { return GET(taken) == GET(added); }

/**
 * @brief      Wait until everything queued is drawn : the frame buffer is wanted.
 */
static void _WaitForAll(void) {
    if (xTaskGetCurrentTaskHandle() == task) return;                                // (It is the drawing that wants it.)
    _Wake();
    while (GET(taken) != GET(added)) vTaskDelay(1);
}

void X16VideoFlush(void) {
    _NextJob()->line = -1;_Queue();
    _WaitForAll();
}

uint8_t *X16FrameBuffer(void) { return frameBuffer; }

static bool _QueueInitialise(void) {
    frameBuffer = DSPGetFrameBuffer();
    jobs = _Allocate(JOBS * sizeof(VIDEOJOB));writes = _Allocate(WRITES * sizeof(uint32_t));
    if (!jobs || !writes) return false;
    xTaskCreatePinnedToCore(_Task,"video",4096,NULL,VIDEO_PRIORITY,&task,VIDEO_CORE);
    while (started == 0) vTaskDelay(1);
    DSPSetWait(_WaitForAll);
    return started > 0;
}

#endif

/**
 * @brief      Start the video. Before anything is written to VERA.
 *
 * @return     false if there is no memory.
 */
/**
 * @brief      The picture : 1.5 times its size, or as it is, in the middle.
 */
void X16SetScaled(bool on) {
    if (on == scaled) return;
    X16VideoFlush();
    scaled = on;X16ScalerSet(on);
    if (DSPGetFrameBuffer() != NULL) { DSPFillRect(0,0,DSP_WIDTH,DSP_HEIGHT,0);DSPFlush(0,DSP_HEIGHT); }
    redraw = true;
}

bool X16IsScaled(void) { return scaled; }

bool X16VideoInitialise(void) { return X16ScalerAllocate() && _DrawInitialise() && _QueueInitialise(); }

/**
 * @brief      A frame is starting. One the same as the last isn't drawn.
 */
void X16VideoStartFrame(bool draw) {
    drawing = draw && (redraw || vera.changed);
    if (!drawing) return;
    redraw = false;
    vera.changed = false;
}

void KEEPINRAM(X16VideoEndLine)(int line) {
    if (!drawing || line >= VERA_SHOWN) return;
    VIDEOJOB *j = _NextJob();
    j->line = line;j->d = vera.display;
    _Queue();
}

/**
 * @brief      The frame is over. If anything changed while it was being drawn, it wasn't all seen.
 */
void X16VideoEndFrame(void) { drawing = false; }
