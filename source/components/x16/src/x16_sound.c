// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      x16_sound.c
//      Purpose :   The X16's sound : the YM2151 and VERA, made on the other core from a queue.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The CPU's writes go in a queue, each with its time. The sound task takes them out a little later,
//      making the sound up to each. So the machine can run a frame as quickly as it likes, and what it
//      did is still heard at the right moments.
//
//      The sound is a few milliseconds behind the least that the machine gets ahead. It is kept there by
//      counting very slightly more or fewer of the machine's cycles in each block than there are.
//
//      What the CPU can see (the YM2151 being busy, its timers, and how full the PCM's FIFO is) is
//      worked out here from the time alone, so doesn't depend on the sound being played.
//
//      Each chip makes sound at its own rate, 55,930 and 48,828 samples a second. Both are changed to the
//      output's by a filter of 8 samples.
//
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <math.h>
#include <stdatomic.h>
#include "x16_local.h"
#include "x16_module.h"
#include "sound_module.h"
#include "ym2151_module.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#define CLOCK           (X16_CLOCK_MHZ * 1000000)
#define PSG_RATIO       ((uint64_t)((25.0 / X16_CLOCK_MHZ / VERA_SOUND_CLOCKS) * 4294967296.0)) // Samples a cycle, with 32 more bits
#define YM_RATIO        ((uint64_t)((double)YM_CLOCK / YM_CLOCKS_A_SAMPLE / CLOCK * 4294967296.0 + 0.5))
#define YM_BUSY         ((uint32_t)((uint64_t)YM_BUSY_CLOCKS * CLOCK / YM_CLOCK))

#define EVENTS          (16384)                                                     // A power of 2
#define BLOCK           (256)                                                       // The most made at once
#define TAPS            (8)
#define PLACES          (64)                                                        // Between two samples
#define MADE            (BLOCK * 5 / 4 + TAPS + 8)

#define NEAREST         (X16_CLOCK_MHZ * 3000)                                      // It should be this far behind, at least
#define FURTHEST        (X16_CLOCK_MHZ * 100000)                                    // More than this and some is missed out
#define WATCHED         (64)                                                        // Blocks, each time that is looked at
#define MOST_CHANGE     (170)                                                       // In a block, of 42,667 : 0.4%
#define SLICE           (1 << 28)                                                   // Cycles missed out in one go

#define SOME            (64)                                                        // Bytes of the FIFO's data that are one event

#define OUTPUT_RATE     (48000)
#define RECORD_FRAMES   (240)                                                       // 40,000 cycles
#define PLACE_BITS      (22)                                                        // Of fraction, for a place in the samples
//
//      How loud each is, in 256ths. VERA's DAC can play all of what it adds up. The YM2151 against it is as
//      the official emulator has its PSG.
//
#define VERA_GAIN       (512)                                                       // (It is halved when it is made.)
#define YM_GAIN         (128)

enum { YM_REGISTER = 0x80,YM_RESET };                                               // What an event is, or a VERA_SOUND_

typedef struct {
    uint32_t time;                                                                  // The low part of the clock
    uint8_t what,reg,data;
} EVENT;

typedef struct {                                                                    // A chip's samples, being changed
    int16_t left[MADE],right[MADE];
    uint64_t start,due;                                                             // How many should have been made, before
    int count;                                                                      // this block and now : 32.32. In the buffers
} RESAMPLER;

static EVENT *events = NULL;
static atomic_uint eventIn,eventOut;                                                // Counts, not places
static atomic_flag making = ATOMIC_FLAG_INIT;                                       // One at a time does the sound
static volatile size_t machineTime = 0;                                             // Its clock (on the board, the low part)

static uint64_t soundTime = 0;                                                      // Where the sound has got to
static RESAMPLER vera48,ym55;                                                       // By their rates
static int16_t filter[PLACES][TAPS];

static struct { uint8_t reg;uint64_t busyUntil; } ymPort;                           // What the CPU sees
static struct { int count;uint8_t phase;uint64_t tick;uint32_t in;int untold; } fifo; // in, and untold, are for the sound

static FILE *recording = NULL;                                                      // A .wav
static uint32_t recorded = 0;                                                       // Bytes in it

static void _CatchUp(uint64_t cycles);

//
//      One output sample needs the 8 around it : a sine over x, faded out, cutting off about at the
//      highest that the output can have.
//
static void _MakeFilter(void) {
    for (int i = 0;i < PLACES;i++) {
        double sum = 0,h[TAPS];
        for (int j = 0;j < TAPS;j++) {
            const double x = j - (TAPS / 2 - 1) - i / (double)PLACES,w = x / (TAPS / 2.0);
            const double sinc = (fabs(x) < 1e-9) ? 1 : sin(M_PI * x * 0.97) / (M_PI * x * 0.97);
            h[j] = (fabs(w) >= 1) ? 0 : sinc * (0.5 + 0.5 * cos(M_PI * w));
            sum += h[j];
        }
        for (int j = 0;j < TAPS;j++) filter[i][j] = lround(h[j] / sum * 16384);
    }
}

bool X16SoundInitialise(void) {
    events = malloc(EVENTS * sizeof(EVENT));
    if (events == NULL) return false;
    _MakeFilter();
    YMInitialise();
    VERASoundReset();
    vera48.count = ym55.count = TAPS;
    SNDSetSource(X16MakeSound);
    return true;
}

//
//      Take the sound for ourselves.
//
static void KEEPINRAM(_Lock)(void) { while (atomic_flag_test_and_set_explicit(&making,memory_order_acquire)) {} }
static void KEEPINRAM(_Unlock)(void) { atomic_flag_clear_explicit(&making,memory_order_release); }

/**
 * @brief      Queue something for the sound to do.
 */
static void KEEPINRAM(_Queue)(int what,uint8_t reg,uint8_t data,uint64_t now) {
    const unsigned in = atomic_load_explicit(&eventIn,memory_order_relaxed);
    if (__builtin_expect(in - atomic_load_explicit(&eventOut,memory_order_acquire) == EVENTS,0)) {
        _Lock();                                                                    // It is full, so nothing is being played,
        if (now > soundTime) _CatchUp(now - soundTime);                             // or not as fast as this : catch up.
        _Unlock();
    }
    events[in & (EVENTS - 1)] = (EVENT){ (uint32_t)now,what,reg,data };
    atomic_store_explicit(&eventIn,in + 1,memory_order_release);
}

//
//      The FIFO, as the CPU sees it : take out what has been played since it was last looked at.
//
static inline __attribute__((always_inline)) uint64_t _Tick(uint64_t now) {
    return (now * 25) >> 12;
}

static inline __attribute__((always_inline)) int _Rate(void) {                      // Over 128 is as if going backwards
    return (vera.soundRate > 128) ? 256 - vera.soundRate : vera.soundRate;
}

static inline __attribute__((always_inline)) int _SampleSize(void) {
    return 1 << (((vera.soundControl >> 4) & 1) + ((vera.soundControl >> 5) & 1));
}

static void KEEPINRAM(_UpdateFIFO)(uint64_t now) {
    const uint64_t tick = _Tick(now);
    uint64_t ticks = tick - fifo.tick;
    if (ticks > VERA_FIFO * 128) ticks = VERA_FIFO * 128;                           // (Enough to empty it at any rate.)
    fifo.tick = tick;
    const uint32_t total = fifo.phase + (uint32_t)ticks * _Rate();                            // (The phase is how far to the next.)
    fifo.phase = total & 127;
    fifo.count -= (total >> 7) * _SampleSize();
    if (fifo.count < 0) fifo.count = 0;
}

bool KEEPINRAM(X16IsFIFOLow)(uint64_t now) {
    if (fifo.count >= VERA_FIFO_LOW) _UpdateFIFO(now);
    return fifo.count < VERA_FIFO_LOW;
}

/**
 * @brief      How long until the FIFO is low.
 */
uint32_t KEEPINRAM(X16CyclesToFIFOLow)(uint64_t now) {
    if (X16IsFIFOLow(now) || _Rate() == 0) return 0xFFFFFFFF;
    const int samples = (fifo.count - VERA_FIFO_LOW) / _SampleSize() + 1;
    const uint32_t ticks = (samples * 128 - fifo.phase + _Rate() - 1) / _Rate();
    return (((fifo.tick + ticks) << 12) + 24) / 25 - now;
}

/**
 * @brief      What AUDIO_CTRL reads as : bit 7 is full, and bit 6 empty.
 */
uint8_t VERASoundControl(void) {
    _UpdateFIFO(x16.now);
    return vera.soundControl | (fifo.count == VERA_FIFO ? 0x80 : 0) | (fifo.count == 0 ? 0x40 : 0);
}

//
//      Tell the sound of the FIFO's data. That is done for many bytes at once, or at the end of the line :
//      at its fastest there are 192,000 a second.
//
static void KEEPINRAM(_TellFIFO)(void) {
    if (fifo.untold != 0) _Queue(VERA_SOUND_DATA,0,fifo.untold,x16.now);
    fifo.untold = 0;
}

/**
 * @brief      VERA has been written to (or reset).
 */
void KEEPINRAM(VERASoundWrite)(int what,uint8_t data) {
    if (what >= VERA_SOUND_PCM) {
        if (what == VERA_SOUND_DATA) {
            if (fifo.count == VERA_FIFO) {
                _UpdateFIFO(x16.now);
                if (fifo.count == VERA_FIFO) return;                                // Still full : it is lost.
            }
            if (fifo.count == 0) _UpdateFIFO(x16.now);                              // (Nothing was played before it came.)
            fifo.count++;
            veraFIFO[fifo.in++ & (VERA_FIFO_SPACE - 1)] = data;
            if (++fifo.untold == SOME) _TellFIFO();
            return;
        } else {
            _TellFIFO();
            _UpdateFIFO(x16.now);                                                   // (vera still has the old rate.)
            if (what == VERA_SOUND_RESET || (what == VERA_SOUND_PCM && (data & 0x80))) fifo.count = 0;
        }
    }
    _Queue(what,0,data,x16.now);
}

//
//      The YM2151. While it is busy, data that is written is lost.
//
static uint64_t _YMSample(uint64_t now) { return now * 44744 / 6400000 + now * 5 / 102400000; } // Of 64 of its clocks

uint8_t KEEPINRAM(X16ReadYM)(uint64_t now) {
    return ((now < ymPort.busyUntil) ? 0x80 : 0) | YMTimerStatus(_YMSample(now));
}

void KEEPINRAM(X16WriteYM)(int reg,uint8_t data,uint64_t now) {
    if (reg == 0) { ymPort.reg = data;return; }
    if (now < ymPort.busyUntil) return;
    ymPort.busyUntil = now + YM_BUSY;
    if (ymPort.reg >= 0x10 && ymPort.reg <= 0x14) YMTimerWrite(ymPort.reg,data,_YMSample(now));
    _Queue(YM_REGISTER,ymPort.reg,data,now);
}

void X16SoundReset(void) {
    ymPort.reg = 0;ymPort.busyUntil = 0;
    YMTimerReset();
    _Queue(YM_RESET,0,0,x16.clock);
}

void KEEPINRAM(X16SoundLine)(void) {
    if (fifo.untold != 0) _TellFIFO();
    machineTime = (size_t)x16.clock;
}

//
//      Make a chip's samples (or not), up to when it should have.
//
static void KEEPINRAM(_MakeVERA)(uint64_t due,bool make,bool hold) {
    const int n = (int)((due >> 32) - (vera48.due >> 32));
    vera48.due = due;
    if (n <= 0) return;
    if (!make) { VERASoundSkip(n);return; }
    VERASoundMake(vera48.left + vera48.count,vera48.right + vera48.count,n,hold);
    vera48.count += n;
}

static void KEEPINRAM(_MakeYM)(uint64_t due,bool make) {
    const int n = (int)((due >> 32) - (ym55.due >> 32));
    ym55.due = due;
    if (n <= 0) return;
    if (!make) { YMSkip(n);return; }
    YMMake(ym55.left + ym55.count,ym55.right + ym55.count,n);
    ym55.count += n;
}

/**
 * @brief      Move the sound on, doing what was queued for the time that goes by.
 *
 * @param[in]  cycles  How much of the machine's time
 * @param[in]  make    Make the sound for it. If not, it is missed out.
 * @param[in]  hold    The machine hasn't got that far : the sound goes on as it is, and time doesn't.
 */
static void KEEPINRAM(_Advance)(uint32_t cycles,bool make,bool hold) {
    const uint64_t veraStart = vera48.due,ymStart = ym55.due;
    vera48.start = veraStart;ym55.start = ymStart;
    if (!hold) {
        unsigned out = atomic_load_explicit(&eventOut,memory_order_relaxed);
        const unsigned in = atomic_load_explicit(&eventIn,memory_order_acquire);
        for (;out != in;out++) {
            const EVENT *e = &events[out & (EVENTS - 1)];
            int32_t when = e->time - (uint32_t)soundTime;
            if (when >= (int32_t)cycles) break;
            if (when < 0) when = 0;                                                 // (Late)
            if (e->what >= YM_REGISTER) {
                const uint64_t due = ymStart + when * YM_RATIO;
                if (due > ym55.due) _MakeYM(due,make);
                if (e->what == YM_RESET) YMReset(); else YMWrite(e->reg,e->data);
            } else {                                                                // The FIFO's data can be early, unless it
                if (e->what != VERA_SOUND_DATA || VERASoundFIFO() < VERA_FIFO_LOW) { // is about to be played : it is quicker.
                    const uint64_t due = veraStart + when * PSG_RATIO;
                    if (due > vera48.due) _MakeVERA(due,make,false);
                }
                VERASoundDo(e->what,e->data);
            }
        }
        atomic_store_explicit(&eventOut,out,memory_order_release);
        soundTime += cycles;
    }
    _MakeVERA(veraStart + cycles * PSG_RATIO,make,hold);
    _MakeYM(ymStart + cycles * YM_RATIO,make);
}

static void _CatchUp(uint64_t cycles) {
    while (cycles != 0) {
        const uint32_t n = (cycles > SLICE) ? SLICE : cycles;
        _Advance(n,false,false);
        cycles -= n;
    }
}

//
//      Take the output from what a chip has made, and add it. Then keep its last few samples, for the
//      start of the next.
//
static void KEEPINRAM(_Resample)(RESAMPLER *r,int32_t *out,int frames,int gain) {
    #ifdef SOUND_MONO
    for (int i = TAPS;i < r->count;i++) r->left[i] = (r->left[i] + r->right[i]) >> 1; // The board only plays that.
    #endif
    const uint32_t step = (uint32_t)(((r->due - r->start) >> (32 - PLACE_BITS)) / frames);
    uint32_t place = (uint32_t)r->start >> (32 - PLACE_BITS);
    for (int i = 0;i < frames;i++) {
        const int16_t *f = filter[(place >> (PLACE_BITS - 6)) & (PLACES - 1)];
        const int16_t *left = r->left + (place >> PLACE_BITS);
        int32_t a = 0;
        for (int j = 0;j < TAPS;j++) a += left[j] * f[j];
        out[i * 2] += (a >> 14) * gain;
        #ifdef SOUND_MONO
        out[i * 2 + 1] = out[i * 2];
        #else
        const int16_t *right = r->right + (place >> PLACE_BITS);
        int32_t b = 0;
        for (int j = 0;j < TAPS;j++) b += right[j] * f[j];
        out[i * 2 + 1] += (b >> 14) * gain;
        #endif
        place += step;
    }
    const int first = r->count - TAPS;
    memmove(r->left,r->left + first,TAPS * sizeof(int16_t));
    memmove(r->right,r->right + first,TAPS * sizeof(int16_t));
    r->count = TAPS;
}

static inline __attribute__((always_inline)) int16_t _Clamp(int32_t v) {
    return (v > 32767) ? 32767 : (v < -32768) ? -32768 : v;
}

/**
 * @brief      Make a block.
 *
 * @param      stereo  Put here
 * @param[in]  frames  Pairs of samples, up to BLOCK
 * @param[in]  cycles  What they are of the machine's time
 */
static void KEEPINRAM(_MakeBlock)(int16_t *stereo,int frames,uint32_t cycles,bool hold) {
    static int32_t mix[BLOCK * 2];
    _Advance(cycles,true,hold);
    memset(mix,0,frames * 2 * sizeof(int32_t));
    _Resample(&vera48,mix,frames,VERA_GAIN);
    _Resample(&ym55,mix,frames,YM_GAIN);
    for (int i = 0;i < frames * 2;i++) stereo[i] = _Clamp(mix[i] >> 8);
}

/**
 * @brief      The sound source : the sound task calls this for each block it plays.
 */
void KEEPINRAM(X16MakeSound)(int16_t *stereo,int frames) {
    static int32_t least = INT32_MAX,change = 0;
    static int blocks = 0,odd = 0;
    _Lock();
    while (frames > 0) {
        const int n = (frames > BLOCK) ? BLOCK : frames;
        odd += n * (CLOCK / 1000);                                                  // Cycles, in 48ths
        int32_t cycles = odd / (OUTPUT_RATE / 1000);
        odd -= cycles * (OUTPUT_RATE / 1000);
        cycles += change * n / BLOCK;
        intptr_t ahead = (intptr_t)(machineTime - (size_t)soundTime) - cycles;      // How far the machine is
        if (ahead > FURTHEST) { _CatchUp(ahead - NEAREST * 2);ahead = NEAREST * 2; }
        if (ahead < least) least = ahead;
        if (++blocks == WATCHED) {                                                  // Go a little faster or slower.
            change = (least - NEAREST) / WATCHED;
            if (change > MOST_CHANGE) change = MOST_CHANGE;
            if (change < -MOST_CHANGE) change = -MOST_CHANGE;
            blocks = 0;least = INT32_MAX;
        }
        _MakeBlock(stereo,n,cycles,ahead < 0);
        stereo += n * 2;frames -= n;
    }
    _Unlock();
}

//
//      A .wav file's header, for this much sound.
//
static void _WriteHeader(uint32_t bytes) {
    const uint32_t rate = OUTPUT_RATE,h[11] = { 0x46464952,bytes + 36,0x45564157,0x20746D66,16,0x00020001,rate,rate * 4,0x00100004,0x61746164,bytes };
    fwrite(h,4,11,recording);
}

/**
 * @brief      Record the sound, instead of playing it. (The PC's file, and only there.)
 */
bool X16StartRecording(const char *name) {
    X16StopRecording();
    #ifdef RUNTIME
    recording = fopen(name,"wb");
    #endif
    if (recording == NULL) return false;
    recorded = 0;
    _WriteHeader(0);
    SNDSetSource(NULL);
    return true;
}

void X16StopRecording(void) {
    if (recording == NULL) return;
    rewind(recording);
    _WriteHeader(recorded);
    fclose(recording);
    recording = NULL;
    SNDSetSource(X16MakeSound);
}

/**
 * @brief      Each frame : if it is being recorded, make its sound now.
 */
void X16SoundFrame(void) {
    if (recording == NULL) return;
    int16_t stereo[RECORD_FRAMES * 2];
    const uint32_t cycles = RECORD_FRAMES * (CLOCK / 1000) / (OUTPUT_RATE / 1000);  // (Exact)
    _Lock();
    while (soundTime + cycles <= x16.clock) {
        _MakeBlock(stereo,RECORD_FRAMES,cycles,false);
        recorded += fwrite(stereo,1,sizeof(stereo),recording);
    }
    _Unlock();
}
