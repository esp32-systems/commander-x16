// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      vera_sound.c
//      Purpose :   VERA's sound : its PSG, of 16 voices, and its PCM, which plays what is in a FIFO.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      From VERA's source : each sample adds up the voices, whose volumes and waves are 9 and 6 bits.
//      The noise there is whatever a shift register, running at 25MHz, has when it is wanted ; so here
//      it is any random number.
//
#include <string.h>
#include <stdlib.h>
#include "vera_module.h"

#define VOICES          (16)
#define PHASE           (0x1FFFF)
#define WINDOW          (64)                                                        // Bytes read from it at once

typedef struct {
    uint32_t phase;                                                                 // 17 bits
    uint16_t step;
    uint8_t volume,wave,width;
    bool left,right;
    int32_t noise;                                                                  // Now, 0-63
} VOICE;

static VOICE voices[VOICES];
static uint32_t noiseBits = 1;

static struct {
    uint8_t control,rate,count;                                                     // The rate is added to the count.
    uint32_t in,out;                                                                // The FIFO : counts, not places
    uint32_t windowEnd;                                                             // The window has up to here, from the
    int16_t left,right;                                                             // Being played, with its volume
} pcm;                                                                              // multiple of WINDOW before it.
static uint8_t window[WINDOW];
uint8_t *veraFIFO = NULL;

//
//      The volumes : half a decibel a step, and 2.26 for the PCM.
//
static const uint16_t volumes[64] = {
    0,4,8,12,16,17,18,20,21,22,23,25,26,28,30,31,33,35,37,40,42,45,47,50,53,56,60,63,67,71,75,80,85,90,95,101,
    107,113,120,127,135,143,151,160,170,180,191,202,214,227,241,255,270,286,303,321,341,361,382,405,429,455,482,511
};
static const uint8_t pcmVolumes[16] = { 0,1,2,3,4,5,6,8,11,14,18,23,30,38,49,64 };

static void _ClearPCM(void) { pcm.out = pcm.in;pcm.windowEnd = 0;pcm.left = pcm.right = 0; }

/**
 * @brief      Make it silent.
 */
void VERASoundReset(void) {
    if (veraFIFO == NULL) veraFIFO = malloc(VERA_FIFO_SPACE);
    memset(voices,0,sizeof(voices));
    memset(&pcm,0,sizeof(pcm));
}

int KEEPINRAM(VERASoundFIFO)(void) { return pcm.in - pcm.out; }

/**
 * @brief      Do a write.
 *
 * @param[in]  what  A PSG register, or VERA_SOUND_ something
 */
void KEEPINRAM(VERASoundDo)(int what,uint8_t data) {
    if (what < VOICES * 4) {
        VOICE *v = &voices[what >> 2];
        switch (what & 3) {
            case 0: v->step = (v->step & 0xFF00) | data;break;
            case 1: v->step = (v->step & 0x00FF) | (data << 8);break;
            case 2: v->volume = data & 63;v->left = (data & 0x40) != 0;v->right = (data & 0x80) != 0;break;
            case 3: v->width = data & 63;v->wave = data >> 6;break;
        }
        return;
    }
    switch (what) {
        case VERA_SOUND_DATA:   pcm.in += data;break;
        case VERA_SOUND_PCM:
            pcm.control = data & 0x3F;
            if (data & 0x80) _ClearPCM();
            break;
        case VERA_SOUND_RATE:   pcm.rate = data;break;
        case VERA_SOUND_RESET:  pcm.control = pcm.rate = 0;_ClearPCM();break;
    }
}

//
//      A voice, playing one kind of wave : its value is 6 bits, less 32.
//
static inline __attribute__((always_inline)) void _Voice(VOICE *v,int32_t *left,int32_t *right,int samples,int wave,bool both) {
    uint32_t phase = v->phase;
    const uint32_t step = v->step,width = v->width,other = v->width ^ 63;
    const int32_t volume = volumes[v->volume];
    int32_t noise = v->noise,*out = v->left ? left : right;
    for (int i = 0;i < samples;i++) {
        int32_t s;
        switch (wave) {
            case 0:     s = ((phase >> 10) > width) ? 0 : 63;break;                 // Pulse
            case 1:     s = (phase >> 11) ^ other;break;                            // Sawtooth
            case 2:     s = (((phase & 0x10000) ? ~phase : phase) >> 10 & 63) ^ other;break; // Triangle
            default:    s = noise;break;
        }
        s = ((s - 32) * volume) >> 3;
        out[i] += s;
        if (both) right[i] += s;
        phase += step;
        if (wave == 3 && phase > PHASE) {
            noiseBits ^= noiseBits << 13;noiseBits ^= noiseBits >> 17;noiseBits ^= noiseBits << 5;
            noise = noiseBits & 63;
        }
        phase &= PHASE;
    }
    v->phase = phase;v->noise = noise;
}

static void KEEPINRAM(_PSG)(int32_t *left,int32_t *right,int samples) {
    for (int i = 0;i < VOICES;i++) {
        VOICE *v = &voices[i];
        if (!v->left && !v->right) { v->phase = 0;continue; }
        if (v->volume == 0) { v->phase = (v->phase + v->step * samples) & PHASE;continue; } // (Its noise is a little old then.)
        const bool both = v->left && v->right;
        switch (v->wave) {
            case 0: if (both) _Voice(v,left,right,samples,0,true); else _Voice(v,left,right,samples,0,false);break;
            case 1: if (both) _Voice(v,left,right,samples,1,true); else _Voice(v,left,right,samples,1,false);break;
            case 2: if (both) _Voice(v,left,right,samples,2,true); else _Voice(v,left,right,samples,2,false);break;
            case 3: if (both) _Voice(v,left,right,samples,3,true); else _Voice(v,left,right,samples,3,false);break;
        }
    }
}

//
//      The FIFO is in slow memory on the board, so a piece at a time is copied from there.
//
static void KEEPINRAM(_Load)(void) {
    const uint32_t start = pcm.out & ~(WINDOW - 1);
    memcpy(window,veraFIFO + (start & (VERA_FIFO_SPACE - 1)),WINDOW);
    pcm.windowEnd = (pcm.in - start < WINDOW) ? pcm.in : start + WINDOW;            // (The rest may not be there yet.)
}

static inline __attribute__((always_inline)) uint8_t _Get(void) {
    if ((int32_t)(pcm.windowEnd - pcm.out) <= 0 || pcm.windowEnd - pcm.out > WINDOW) _Load();
    return window[pcm.out++ & (WINDOW - 1)];
}

//
//      The PCM's next sample. What is left if there isn't all of one is lost.
//
static void KEEPINRAM(_NextPCM)(void) {
    const bool stereo = (pcm.control & 0x10) != 0,wide = (pcm.control & 0x20) != 0;
    if (VERASoundFIFO() < (1 << (stereo + wide))) { _ClearPCM();return; }
    const int32_t volume = pcmVolumes[pcm.control & 15];
    int32_t l = wide ? _Get() : 0;
    l = (int16_t)(l | _Get() << 8);
    int32_t r = l;
    if (stereo) { r = wide ? _Get() : 0;r = (int16_t)(r | _Get() << 8); }
    pcm.left = (l * volume) >> 6;pcm.right = (r * volume) >> 6;
    if (pcm.in == pcm.out) pcm.left = pcm.right = 0;                                // (Once it is empty nothing is heard.)
}

static inline __attribute__((always_inline)) bool _IsPCMDue(void) {                 // When bit 7 of the count changes
    const uint8_t old = pcm.count;
    pcm.count += pcm.rate;
    return ((old ^ pcm.count) & 0x80) != 0;
}

/**
 * @brief      Make some sound.
 *
 * @param      left     Put here, and
 * @param      right    here. Both at once, it could be twice what 16 bits can hold, so this is half.
 * @param[in]  samples  How many
 * @param[in]  hold     Don't take any more of the PCM : the CPU is late, and may have more to put there.
 */
void KEEPINRAM(VERASoundMake)(int16_t *left,int16_t *right,int samples,bool hold) {
    int32_t l[32],r[32];
    while (samples > 0) {
        const int n = (samples > 32) ? 32 : samples;
        memset(l,0,n * 4);memset(r,0,n * 4);
        _PSG(l,r,n);
        if (pcm.in != pcm.out || pcm.left != 0 || pcm.right != 0) {
            for (int i = 0;i < n;i++) {
                if (!hold && _IsPCMDue()) _NextPCM();
                l[i] += pcm.left;r[i] += pcm.right;
            }
        } else {
            pcm.count += pcm.rate * n;
        }
        for (int i = 0;i < n;i++) { left[i] = l[i] >> 1;right[i] = r[i] >> 1; }
        left += n;right += n;samples -= n;
    }
}

/**
 * @brief      Let time go by without making any sound.
 */
void VERASoundSkip(int samples) {
    for (int i = samples;i > 0 && pcm.in != pcm.out;i--) if (_IsPCMDue()) _NextPCM();
    for (int i = 0;i < VOICES;i++) voices[i].phase = (voices[i].phase + (uint32_t)voices[i].step * samples) & PHASE;
}
