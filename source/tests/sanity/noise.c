// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      noise.c
//      Purpose :   The sanity check's sound : what a YM2151 (8 channels of 4 operators, with
//                  envelopes) and VERA's 16 voices cost. It is to be timed, not listened to.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The FM is done the way the chip does : a table of the logarithm of a quarter of a sine,
//      the envelope added to it, and a table to turn it back. Each channel makes a block at a
//      time, so its operators stay in registers. The envelopes move every 3 samples.
//
#include <string.h>
#include <math.h>
#include "noise.h"

#define BLOCK           (240)                                                       // (A multiple of 3)

typedef struct {
    uint32_t phase,step;                                                            // 10.10 bits
    uint32_t level;                                                                 // Attenuation, 10.10 bits
    uint32_t rate;                                                                  // Added to it
    uint32_t total;                                                                 // Its volume
} OPERATOR;

typedef struct {
    OPERATOR op[4];
    int32_t last[2];                                                                // The first one's output, fed back
    int algorithm;
    bool left,right;
} CHANNEL;

typedef struct { uint32_t phase,step;int volume,wave,width;bool left,right; } VOICE;

static uint16_t *logSine,*power;                                                    // 1024 (with the sign), and 4096
static CHANNEL *channels;
static VOICE voices[16];
static int32_t *mixLeft,*mixRight;
static uint32_t noise = 1;

/**
 * @brief      The tables, and all of it playing.
 */
void NSEInitialise(void) {
    logSine = MCAllocateInternal(1024 * 2);
    power = MCAllocateInternal(4096 * 2);
    channels = MCAllocateInternal(8 * sizeof(CHANNEL));
    mixLeft = MCAllocateInternal(1024 * 4);
    mixRight = MCAllocateInternal(1024 * 4);
    for (int i = 0;i < 1024;i++) {                                                  // 256 is half. Bit 15 is the sign.
        double s = fabs(sin((i + 0.5) * 2 * 3.14159265358979 / 1024));
        logSine[i] = (uint16_t)(-log2(s) * 256 + 0.5) | ((i & 512) ? 0x8000 : 0);
    }
    for (int i = 0;i < 4096;i++) power[i] = (uint16_t)(8191 * pow(2,-i / 256.0) + 0.5);
    for (int c = 0;c < 8;c++) {
        for (int o = 0;o < 4;o++) channels[c].op[o] = (OPERATOR){ 0,(c * 1777 + 4000) * (o + 1),0,40 + o * 7 + c,o * 8 };
        channels[c].algorithm = c;                                                  // One of each
        channels[c].left = channels[c].right = true;
    }
    for (int v = 0;v < 16;v++) voices[v] = (VOICE){ 0,300 + v * 97,20 + v,v & 3,32,true,true };
}

static inline __attribute__((always_inline)) int32_t _Operator(OPERATOR *o,int32_t modulation) {
    uint32_t s = logSine[((o->phase >> 10) + modulation) & 1023];
    o->phase += o->step;
    uint32_t a = (s & 0x7FFF) + ((o->level >> 10) << 2) + (o->total << 3);
    int32_t v = (a < 4096) ? power[a] : 0;
    return (s & 0x8000) ? -v : v;
}

static inline __attribute__((always_inline)) void _Envelope(OPERATOR *o) {          // Falls, then starts again.
    o->level += o->rate;
    if (o->level >= (1023 << 10)) o->level = 0;
}

//
//      One channel, for one way of connecting its operators.
//
static inline __attribute__((always_inline)) void _Channel(CHANNEL *channel,int32_t *left,int32_t *right,int samples,int algorithm) {
    CHANNEL c = *channel;
    for (int i = 0;i < samples;i++) {
        if (i % 3 == 0) for (int j = 0;j < 4;j++) _Envelope(&c.op[j]);
        int32_t a = _Operator(&c.op[0],(c.last[0] + c.last[1]) >> 5),b,d,e,out;
        c.last[0] = c.last[1];c.last[1] = a;
        switch (algorithm) {
            case 0: b = _Operator(&c.op[1],a >> 2);d = _Operator(&c.op[2],b >> 2);out = _Operator(&c.op[3],d >> 2);break;
            case 1: b = _Operator(&c.op[1],0);d = _Operator(&c.op[2],(a + b) >> 2);out = _Operator(&c.op[3],d >> 2);break;
            case 2: b = _Operator(&c.op[1],0);d = _Operator(&c.op[2],b >> 2);out = _Operator(&c.op[3],(a + d) >> 2);break;
            case 3: b = _Operator(&c.op[1],a >> 2);d = _Operator(&c.op[2],0);out = _Operator(&c.op[3],(b + d) >> 2);break;
            case 4: b = _Operator(&c.op[1],a >> 2);d = _Operator(&c.op[2],0);out = b + _Operator(&c.op[3],d >> 2);break;
            case 5: out = _Operator(&c.op[1],a >> 2) + _Operator(&c.op[2],a >> 2) + _Operator(&c.op[3],a >> 2);break;
            case 6: out = _Operator(&c.op[1],a >> 2) + _Operator(&c.op[2],0) + _Operator(&c.op[3],0);break;
            default:out = a + _Operator(&c.op[1],0) + _Operator(&c.op[2],0) + _Operator(&c.op[3],0);break;
        }
        if (c.left) left[i] += out;
        if (c.right) right[i] += out;
    }
    *channel = c;
}

/**
 * @brief      The FM : each channel's own loop, so what it is isn't tested for every sample.
 */
void KEEPINRAM(NSEMakeFM(int32_t *left,int32_t *right,int samples)) {
    for (int i = 0;i < 8;i++) {
        CHANNEL *c = &channels[i];
        switch (c->algorithm) {
            case 0: _Channel(c,left,right,samples,0);break;
            case 1: _Channel(c,left,right,samples,1);break;
            case 2: _Channel(c,left,right,samples,2);break;
            case 3: _Channel(c,left,right,samples,3);break;
            case 4: _Channel(c,left,right,samples,4);break;
            case 5: _Channel(c,left,right,samples,5);break;
            case 6: _Channel(c,left,right,samples,6);break;
            case 7: _Channel(c,left,right,samples,7);break;
        }
    }
}

/**
 * @brief      VERA's voices : pulse, sawtooth, triangle and noise.
 */
void KEEPINRAM(NSEMakePSG(int32_t *left,int32_t *right,int samples)) {
    for (int v = 0;v < 16;v++) {
        VOICE voice = voices[v];
        for (int i = 0;i < samples;i++) {
            voice.phase = (voice.phase + voice.step) & 0x1FFFF;
            int32_t p = voice.phase >> 11,s;                                        // 6 bits
            switch (voice.wave) {
                case 0:     s = (p > voice.width) ? 0 : 63;break;
                case 1:     s = p;break;
                case 2:     s = (p & 32) ? (p ^ 63) * 2 : p * 2;break;
                default:    noise = (noise >> 1) ^ (-(noise & 1) & 0xB400);s = noise & 63;break;
            }
            s = (s - 32) * voice.volume;
            if (voice.left) left[i] += s;
            if (voice.right) right[i] += s;
        }
        voices[v] = voice;
    }
}

static volatile int32_t listen;                                                     // (So it isn't left out)

static void _Make(void (*make)(int32_t *,int32_t *,int),int samples) {
    while (samples > 0) {
        int n = (samples < BLOCK) ? samples : BLOCK;
        memset(mixLeft,0,n * 4);memset(mixRight,0,n * 4);
        make(mixLeft,mixRight,n);
        listen = mixLeft[0] + mixRight[n - 1];
        samples -= n;
    }
}

/**
 * @brief      The sound for one frame.
 */
void NSEFrame(void) {
    _Make(NSEMakeFM,FM_RATE / 60);
    _Make(NSEMakePSG,PSG_RATE / 60);
}

/**
 * @brief      The sound for a millisecond.
 */
void NSEMillisecond(void) {
    _Make(NSEMakeFM,FM_RATE / 1000 + 1);
    _Make(NSEMakePSG,PSG_RATE / 1000 + 1);
}

/**
 * @brief      Time a second of each.
 */
void NSETime(void) {
    uint64_t start = COMClockMicroseconds();
    _Make(NSEMakeFM,FM_RATE);
    uint32_t fm = COMClockMicroseconds() - start;
    start = COMClockMicroseconds();
    _Make(NSEMakePSG,PSG_RATE);
    uint32_t psg = COMClockMicroseconds() - start;
    LOG("SOUND YM2151 %u.%u%% of a core, PSG %u.%u%%",(unsigned)fm / 10000,(unsigned)fm / 1000 % 10,
                (unsigned)psg / 10000,(unsigned)psg / 1000 % 10);
}
