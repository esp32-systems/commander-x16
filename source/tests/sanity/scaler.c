// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      scaler.c
//      Purpose :   The P4's own scaler (the PPA) : strips of 640 x 16, of 16 bit pixels, are
//                  made 960 x 24, mixed, in the frame buffer. Only on the board.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      There are two strips, so one can be drawn while the other is being scaled. 16 lines are
//      exactly 24, so each strip starts at the same place in the pattern of mixing.
//
#ifndef RUNTIME

#include "drawing.h"
#include "driver/ppa.h"
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

static ppa_client_handle_t client;
static uint8_t *frameBuffer;
static uint16_t *strips[2];
static SemaphoreHandle_t freeStrips;                                                // How many are free
static int next = 0;

static bool IRAM_ATTR _Done(ppa_client_handle_t c,ppa_event_data_t *event,void *user) {
    BaseType_t woken = pdFALSE;
    xSemaphoreGiveFromISR(freeStrips,&woken);
    return woken == pdTRUE;
}

/**
 * @brief      Start it (on core 1, so that its interrupts are there).
 */
void SCLInitialise(void) {
    ppa_client_config_t config = { .oper_type = PPA_OPERATION_SRM,.max_pending_trans_num = 2 };
    ppa_event_callbacks_t callbacks = { .on_trans_done = _Done };
    if (ppa_register_client(&config,&client) != ESP_OK ||
        ppa_client_register_event_callbacks(client,&callbacks) != ESP_OK) ERROR("Scaler");
    freeStrips = xSemaphoreCreateCounting(2,2);
    for (int i = 0;i < 2;i++) {
        strips[i] = heap_caps_aligned_calloc(64,640 * SCL_LINES,2,MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA);
        if (strips[i] == NULL) ERROR("Scaler memory");
    }
    frameBuffer = DSPGetFrameBuffer();
}

/**
 * @return     A strip to draw in (SCL_LINES lines of 640), when one is free.
 */
uint16_t *SCLStrip(void) {
    xSemaphoreTake(freeStrips,portMAX_DELAY);
    return strips[next];
}

/**
 * @brief      Scale the strip SCLStrip() gave. This doesn't wait.
 *
 * @param[in]  y     Its first line, of 480
 */
void SCLSend(int y) {
    ppa_srm_oper_config_t op = {
        .in = { .buffer = strips[next],.pic_w = 640,.pic_h = SCL_LINES,.block_w = 640,.block_h = SCL_LINES,
                .srm_cm = PPA_SRM_COLOR_MODE_RGB565 },
        .out = { .buffer = frameBuffer,.buffer_size = DSP_STRIDE * DSP_HEIGHT,.pic_w = DSP_WIDTH,.pic_h = DSP_HEIGHT,
                 .block_offset_x = 160,.block_offset_y = y * 3 / 2,.srm_cm = PPA_SRM_COLOR_MODE_RGB888 },
        .scale_x = 1.5,.scale_y = 1.5,.mode = PPA_TRANS_MODE_NON_BLOCKING,
    };
    if (ppa_do_scale_rotate_mirror(client,&op) != ESP_OK) ERROR("Scaler");
    next ^= 1;
}
#endif
