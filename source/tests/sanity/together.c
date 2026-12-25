// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      together.c
//      Purpose :   Everything at once, for about a minute : the 65C02 at 8MHz on core 0, and
//                  drawing on core 1, with the sound on one or the other. Only on the board.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Core 0 runs a frame, then waits until the next is due (16.8ms). It is late if it was
//      still running then. Core 1 draws the newest frame when it has finished the last, so if
//      it is slow some aren't drawn. The sound on core 1 has its own task, which goes before the
//      drawing, and makes a millisecond at a time : all of a frame's at once kept the scaler
//      waiting for its next strip.
//
#include "together.h"
#include "machine.h"
#include "cpuloops.h"
#include "drawing.h"
#include "noise.h"

#ifdef RUNTIME
void TogetherAll(void) {}
void TogetherShow(void) {}
#else

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"

#define FRAME_US        (16800)
#define FRAMES_EACH     (90)                                                        // For each of the 65C02 programs

static volatile int frame;                                                          // The one core 0 is doing
static volatile int drawn;                                                          // How many core 1 has
static volatile PICTURE picture;
static volatile SCALING scaling = SCALE_HARDWARE;
static volatile bool soundHere;                                                     // Is the sound on core 1 ?
static TaskHandle_t drawTask;

static void _DrawTask(void *unused) {
    while (true) {
        ulTaskNotifyTake(pdTRUE,portMAX_DELAY);                                     // (One, however many there were)
        DRWFrame(picture,scaling,frame & 255);
        drawn++;
    }
}

static void _SoundTask(void *unused) {
    TickType_t last = xTaskGetTickCount();                                          // (A tick is a millisecond.)
    while (true) {
        vTaskDelayUntil(&last,1);
        if (soundHere) NSEMillisecond();
    }
}

/**
 * @brief      Run each 65C02 program for a second and a half, with one picture, and log it.
 */
static void _Run(const char *name,PICTURE show,bool soundOnCore1) {
    int late = 0,worst = 0,shown = 0;
    uint32_t longest = 0,worstBusy = 0;
    bool ok = true;
    picture = PICTURE_NONE;
    vTaskDelay(50);                                                                 // (The one being drawn is done.)
    DRWSetUp(show);
    picture = show;
    soundHere = soundOnCore1;
    for (int p = 0;p < CPU_PROGRAMS;p++) {
        int over = 0,before;
        uint32_t busy = 0;
        CPUStart(&regionMap,p);
        vera.enable = 1;
        before = drawn;
        uint64_t due = COMClockMicroseconds();
        for (int i = 0;i < FRAMES_EACH;i++) {
            uint64_t start = COMClockMicroseconds();
            frame++;
            xTaskNotifyGive(drawTask);
            if (!soundOnCore1) NSEFrame();
            CPURunFrame(&regionMap,&over);
            uint64_t now = COMClockMicroseconds();
            busy += now - start;
            if (now - start > longest) longest = now - start;
            due += FRAME_US;
            if (now > due) { late++;due = now; }
            while (COMClockMicroseconds() + 2000 < due) vTaskDelay(1);
            while (COMClockMicroseconds() < due) {}
        }
        shown += drawn - before;
        ok &= CPUCheck(p);
        if (busy > worstBusy) { worstBusy = busy;worst = p; }
    }
    int frames = FRAMES_EACH * CPU_PROGRAMS;
    LOG("ALL %-10s sound on core %d %s : %d frames, late %d, drawn %d (%d%%). Worst %u%% of core 0 (%s), longest %u us",
            name,soundOnCore1 ? 1 : 0,ok ? "ok" : "FAILED",frames,late,shown,shown * 100 / frames,
            (unsigned)(worstBusy / (FRAMES_EACH * FRAME_US / 100)),CPUName(worst),(unsigned)longest);
}

/**
 * @brief      Each picture, with the sound on core 1.
 */
void TogetherAll(void) {
    xTaskCreatePinnedToCore(_DrawTask,"draw",8192,NULL,5,&drawTask,1);
    xTaskCreatePinnedToCore(_SoundTask,"sound",8192,NULL,10,NULL,1);
    _Run("text",PICTURE_TEXT,true);                                                 // (With it on core 0 there was nothing
    _Run("640 x 480",PICTURE_WORST,true);                                           // left there : see limits.md.)
    _Run("320 x 240",PICTURE_WORST_LOW,true);
    LOG("ALL internal RAM left : %u, the largest piece %u",(unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
}

/**
 * @brief      Show the text for ever, mixed for 8 seconds, then not, to see which is the more
 *             readable. The top line says which it is.
 */
void TogetherShow(void) {
    soundHere = false;
    picture = PICTURE_NONE;
    vTaskDelay(100);
    DRWSetUp(PICTURE_TEXT);
    picture = PICTURE_TEXT;
    for (int i = 0;;i++) {
        bool mixed = (i & 1) == 0;
        DRWLabel(mixed ? "MIXED (THE SCALER)" : "NOT MIXED (COPIED)");
        scaling = mixed ? SCALE_HARDWARE : SCALE_COPIED;
        LOG("SHOW text %s",mixed ? "mixed" : "not mixed");
        for (int t = 0;t < 80;t++) {
            xTaskNotifyGive(drawTask);
            vTaskDelay(100);
        }
    }
}
#endif
