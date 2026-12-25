// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      x16_scaler.c
//      Purpose :   640 x 16 strips to 960 x 24, mixed : by the P4's scaler, or on the PC by software.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      There are two strips, so one can be drawn while the other is being scaled. 16 lines are
//      exactly 24, so each strip starts at the same place in the pattern of mixing.
//

#include <stdlib.h>
#include "x16_local.h"
#include "x16_video.h"
#include "display_module.h"

#define LEFT            ((DSP_WIDTH - 960) / 2)

static uint16_t *strips[2];
static int next = 0;
static bool whole = true;                                                           // Or as it is, 640 x 480, in the middle

/**
 * @brief      Scale it, or not. Not while a frame is being drawn.
 */
void X16ScalerSet(bool scaled) { whole = scaled; }

#ifndef RUNTIME

#include "driver/ppa.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static ppa_client_handle_t client;
static uint8_t *frameBuffer;
static SemaphoreHandle_t freeStrips;                                                // How many are free

static bool IRAM_ATTR _Done(ppa_client_handle_t c,ppa_event_data_t *event,void *user) {
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(freeStrips,&woken);
    return woken == pdTRUE;
}

/**
 * @brief      Allocate the strips. Do this early, while there are large pieces of memory it can use.
 */
bool X16ScalerAllocate(void) {
    for (int i = 0;i < 2;i++) {
        strips[i] = heap_caps_aligned_calloc(64,640 * X16_STRIP,2,MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
    }
    return strips[0] != NULL && strips[1] != NULL;
}

/**
 * @brief      Start it (on core 1, so that its interrupts are there).
 */
bool X16ScalerInitialise(void) {
    ppa_client_config_t config = { .oper_type = PPA_OPERATION_SRM,.max_pending_trans_num = 2 };
    ppa_event_callbacks_t callbacks = { .on_trans_done = _Done };
    if (ppa_register_client(&config,&client) != ESP_OK ||
        ppa_client_register_event_callbacks(client,&callbacks) != ESP_OK) return false;
    freeStrips = xSemaphoreCreateCounting(2,2);
    return freeStrips != NULL;
}

/**
 * @return     A strip to draw in, when one is free.
 */
uint16_t *X16ScalerStrip(void) {
    xSemaphoreTake(freeStrips,portMAX_DELAY);
    return strips[next];
}

/**
 * @brief      Don't show the strip X16ScalerStrip() gave after all.
 */
void X16ScalerForget(void) { xSemaphoreGive(freeStrips); }

/**
 * @brief      Wait until everything sent has been done.
 */
void X16ScalerWait(void) {
    for (int i = 0;i < 2;i++) xSemaphoreTake(freeStrips,portMAX_DELAY);
    for (int i = 0;i < 2;i++) xSemaphoreGive(freeStrips);
}

/**
 * @brief      Scale the strip X16ScalerStrip() gave. This doesn't wait.
 *
 * @param[in]  y     Its first line, of 480
 */
void X16ScalerSend(int y) {
    if (frameBuffer == NULL) frameBuffer = X16FrameBuffer();
    ppa_srm_oper_config_t op = {
        .in = { .buffer = strips[next],.pic_w = 640,.pic_h = X16_STRIP,.block_w = 640,.block_h = X16_STRIP,
                .srm_cm = PPA_SRM_COLOR_MODE_RGB565 },
        .out = { .buffer = frameBuffer,.buffer_size = DSP_STRIDE * DSP_HEIGHT,.pic_w = DSP_WIDTH,.pic_h = DSP_HEIGHT,
                 .block_offset_x = whole ? LEFT : (DSP_WIDTH - 640) / 2,.block_offset_y = whole ? y * 3 / 2 : y + (DSP_HEIGHT - 480) / 2,.srm_cm = PPA_SRM_COLOR_MODE_RGB888 },
        .scale_x = whole ? 1.5 : 1.0,.scale_y = whole ? 1.5 : 1.0,.mode = PPA_TRANS_MODE_NON_BLOCKING,
    };
    if (ppa_do_scale_rotate_mirror(client,&op) != ESP_OK) xSemaphoreGive(freeStrips);
    next ^= 1;
}

#else

bool X16ScalerInitialise(void) { return true; }

bool X16ScalerAllocate(void) {
    for (int i = 0;i < 2;i++) strips[i] = calloc(640 * X16_STRIP,2);
    return strips[0] != NULL && strips[1] != NULL;
}

uint16_t *X16ScalerStrip(void) { return strips[next]; }
void X16ScalerForget(void) { }
void X16ScalerWait(void) { }

//
//      Two pixels to three, of 3 bytes, with half of each in the middle.
//
static void _Widen(uint8_t *to,const uint16_t *from) {
    for (int i = 0;i < 640;i += 2,to += 9) {
        for (int j = 0;j < 2;j++) {
            const int c = from[i + j],r = c >> 11,g = (c >> 5) & 63,b = c & 31;
            uint8_t *p = to + j * 6;
            p[0] = (b << 3) | (b >> 2);p[1] = (g << 2) | (g >> 4);p[2] = (r << 3) | (r >> 2);
        }
        for (int j = 0;j < 3;j++) to[3 + j] = (to[j] + to[6 + j]) >> 1;
    }
}

static void _SendSmall(int y) {
    static uint8_t row[DSP_STRIDE];
    const int at = (DSP_WIDTH - 640) / 2 * 3;
    for (int i = 0;i < X16_STRIP;i++) {
        const uint16_t *from = strips[next] + i * 640;
        uint8_t *p = row + at;
        for (int x = 0;x < 640;x++,p += 3) {
            const int c = from[x],r = c >> 11,g = (c >> 5) & 63,b = c & 31;
            p[0] = (b << 3) | (b >> 2);p[1] = (g << 2) | (g >> 4);p[2] = (r << 3) | (r >> 2);
        }
        DSPRowOutput(row,at,640 * 3,y + i + (DSP_HEIGHT - 480) / 2,1);
    }
    next ^= 1;
}

void X16ScalerSend(int y) {
    if (!whole) { _SendSmall(y);return; }
    for (int i = 0;i < X16_STRIP;i += 2) {
        static uint8_t top[DSP_STRIDE],middle[DSP_STRIDE],bottom[DSP_STRIDE];
        const int row = (y + i) * 3 / 2,at = LEFT * 3;
        _Widen(top + at,strips[next] + i * 640);
        _Widen(bottom + at,strips[next] + (i + 1) * 640);
        for (int j = at;j < at + 960 * 3;j++) middle[j] = (top[j] + bottom[j]) >> 1;
        DSPRowOutput(top,at,960 * 3,row,1);
        DSPRowOutput(middle,at,960 * 3,row + 1,1);
        DSPRowOutput(bottom,at,960 * 3,row + 2,1);
    }
    next ^= 1;
}

#endif
