// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      ym2151.c
//      Purpose :   The YM2151's sound.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Written from the data sheet, and what is known of how the chip does it :
//
//      - Each operator has a phase of 20 bits, the top 10 of them a place in a sine wave.
//      - The sine is a table of logarithms, so volumes are added to it, and another table turns the
//        total back : 13 bits and a sign.
//      - The envelope is 10 bits, 0 loudest, 0.094dB each. It moves every third sample, by a pattern of
//        steps that repeats every 8.
//
//      Each channel makes all its samples of a block before the next one does. It goes from one change of
//      its envelopes to the next : between them (often a hundred samples) all that changes are the
//      phases. The LFO also moves only with the envelopes : it is every sample on the chip. Channels
//      that can't be heard aren't worked out.
//
#include <string.h>
#include <math.h>
#include "ym2151_module.h"
#include "common_module.h"

#define CHANNELS        (8)
#define SILENT          (832)                                                       // An envelope that gives 0
#define QUIETEST        (1023)
#define PHASE_MASK      (0xFFFFF)
#define KEY_BY_CSM      (2)
#define BLOCK           (240)                                                       // Samples made at once
#define MOVES           (BLOCK / 3 + 2)                                             // of the envelopes in that
#define NEVER           (1 << 24)

enum { M1,M2,C1,C2 };                                                               // In the order of the registers
enum { ATTACK,DECAY,SUSTAIN,RELEASE };

typedef struct {
    uint32_t phase,step;
    int32_t level;                                                                  // The envelope
    int32_t total;                                                                  // TL, as an envelope
    int32_t sustain;                                                                // Where the decay changes
    uint8_t state,key;
    uint8_t rate[4];                                                                // For each state, 0-63
    bool tremolo;
    uint8_t detune,multiply,coarse,scaling;                                         // From the registers
    uint8_t speed[4];                                                               // And the rates, 0-31
} OPERATOR;

typedef struct {
    OPERATOR op[4];
    int32_t last[2];                                                                // M1's last two
    uint8_t code,fraction;                                                          // KC, KF
    uint8_t algorithm,feedback,vibrato,tremolo;                                     // CON, FB, PMS, AMS
    bool left,right;
    int32_t bend;                                                                   // What the LFO adds, in 64ths of a semitone
} CHANNEL;

static CHANNEL channels[CHANNELS];
static uint16_t logSine[1024];                                                      // Bit 15 is the sign.
static uint16_t power[256];
static uint16_t notes[768];                                                         // Steps, for octave 2

static struct {
    uint32_t envelope;                                                              // Counts its moves
    int third;                                                                      // Samples since the last
    uint32_t phase;                                                                 // The LFO : its top 8 bits
    uint8_t frequency,wave,random;
    int tremolo,vibrato;                                                            // AMD, PMD
    bool stopped;
    int32_t am,pm;                                                                  // What it gives : 0-255, and -128-127
    uint8_t noise;                                                                  // The register
    uint32_t noiseBits,noiseCount;
    int timer;                                                                      // Timer A, as CSM uses it
    int timerLeft;
    uint8_t timerControl;
} ym;

static int32_t ams[MOVES],pms[MOVES];                                               // What it gives in this block

//
//      What a detune of 1, 2 or 3 adds to the step, by the octave and quarter of it (the data sheet's
//      table, which is in Hz).
//
static const uint8_t detunes[32][3] = {
    { 0,1,2 },{ 0,1,2 },{ 0,1,2 },{ 0,1,2 },{ 1,2,2 },{ 1,2,3 },{ 1,2,3 },{ 1,2,3 },
    { 1,2,4 },{ 1,3,4 },{ 1,3,4 },{ 1,3,5 },{ 2,4,5 },{ 2,4,6 },{ 2,4,6 },{ 2,5,7 },
    { 2,5,8 },{ 3,6,8 },{ 3,6,9 },{ 3,7,10 },{ 4,8,11 },{ 4,8,12 },{ 4,9,13 },{ 5,10,14 },
    { 5,11,16 },{ 6,12,17 },{ 6,13,19 },{ 7,14,20 },{ 8,16,22 },{ 8,16,22 },{ 8,16,22 },{ 8,16,22 }
};

static const uint16_t coarseDetunes[4] = { 0,384,500,608 };                         // DT2, in 64ths of a semitone

//
//      How far the envelope moves, in 8 moves, 4 bits each : for the rates' low 2 bits, and then the
//      quick rates from 48.
//
static const uint32_t moves[4 + 16] = {
    0x10101010,0x10111010,0x11101110,0x11111110,
    0x11111111,0x21112111,0x21212121,0x22212221,0x22222222,0x42224222,0x42424242,0x44424442,
    0x44444444,0x84448444,0x84848484,0x88848884,0x88888888,0x88888888,0x88888888,0x88888888
};

/**
 * @brief      Make the tables.
 */
void YMInitialise(void) {
    for (int i = 0;i < 1024;i++) {
        const double s = fabs(sin((i + 0.5) * M_PI / 512));
        logSine[i] = (uint16_t)lround(-log2(s) * 256) | ((i & 512) ? 0x8000 : 0);
    }
    for (int i = 0;i < 256;i++) power[i] = (uint16_t)lround(pow(2,(255 - i) / 256.0) * 1024) << 2;
    const double a = 440.0 * YM_CLOCKS_A_SAMPLE * (1 << 20) / YM_CLOCK / 4;         // A in octave 2 : 8 semitones up it
    for (int i = 0;i < 768;i++) notes[i] = (uint16_t)lround(a * pow(2,(i - 8 * 64) / 768.0));
    YMReset();
}

//
//      The step of an operator's phase.
//
static void KEEPINRAM(_SetStep)(const CHANNEL *c,OPERATOR *o) {
    const int note = c->code & 15;
    int place = (c->code >> 4) * 768 + (note - (note >> 2)) * 64 + c->fraction + c->bend + coarseDetunes[o->coarse];
    if (place < 0) place = 0;
    if (place > 8 * 768 - 1) place = 8 * 768 - 1;
    const int octave = place / 768;
    int32_t step = notes[place % 768];
    step = (octave >= 2) ? step << (octave - 2) : step >> (2 - octave);
    if ((o->detune & 3) != 0) {
        const int32_t d = detunes[c->code >> 2][(o->detune & 3) - 1];
        step += (o->detune & 4) ? -d : d;
    }
    step &= 0x1FFFF;
    o->step = (o->multiply == 0) ? step >> 1 : step * o->multiply;
}

//
//      The rates of an operator's envelope, which are quicker for higher notes.
//
static void _SetRates(const CHANNEL *c,OPERATOR *o) {
    const int more = (c->code >> 2) >> (3 - o->scaling);
    for (int i = 0;i < 4;i++) {
        const int r = o->speed[i] * 2 + more;
        o->rate[i] = (o->speed[i] == 0) ? 0 : (r > 63) ? 63 : r;
    }
}

static void _SetNote(CHANNEL *c) {
    for (int i = 0;i < 4;i++) { _SetStep(c,&c->op[i]);_SetRates(c,&c->op[i]); }
}

static void KEEPINRAM(_Start)(OPERATOR *o) {
    o->phase = 0;
    o->state = ATTACK;
    if (o->rate[ATTACK] >= 62) { o->level = 0;o->state = DECAY; }
}

//
//      A key goes down or up. CSM's are its own : neither lets the other's go.
//
static void KEEPINRAM(_Key)(OPERATOR *o,uint8_t which,bool down) {
    const uint8_t old = o->key;
    o->key = down ? old | which : old & ~which;
    if (old == 0 && o->key != 0) _Start(o);
    if (old != 0 && o->key == 0) o->state = RELEASE;
}

void YMReset(void) {
    memset(&ym,0,sizeof(ym));
    memset(channels,0,sizeof(channels));
    ym.noiseBits = 1;
    for (int i = 0;i < CHANNELS;i++) {
        for (int j = 0;j < 4;j++) { channels[i].op[j].level = QUIETEST;channels[i].op[j].state = RELEASE; }
        for (int r = 0x20;r < 0x100;r += 8) YMWrite(r + i,0);
    }
}

static void _WriteChannel(CHANNEL *c,int which,uint8_t data) {                      // $20 to $3F
    switch (which) {
        case 0:
            c->algorithm = data & 7;c->feedback = (data >> 3) & 7;
            c->left = (data & 0x40) != 0;c->right = (data & 0x80) != 0;
            break;
        case 1: c->code = data & 0x7F;_SetNote(c);break;
        case 2: c->fraction = data >> 2;_SetNote(c);break;
        case 3:
            c->tremolo = data & 3;c->vibrato = (data >> 4) & 7;
            if (c->vibrato == 0 && c->bend != 0) { c->bend = 0;_SetNote(c); }
            break;
    }
}

static void _WriteOperator(CHANNEL *c,OPERATOR *o,int which,uint8_t data) {         // $40 to $FF
    switch (which) {
        case 0: o->detune = (data >> 4) & 7;o->multiply = data & 15;_SetStep(c,o);break;
        case 1: o->total = (data & 0x7F) << 3;break;
        case 2: o->scaling = data >> 6;o->speed[ATTACK] = data & 31;_SetRates(c,o);break;
        case 3: o->tremolo = data >> 7;o->speed[DECAY] = data & 31;_SetRates(c,o);break;
        case 4: o->coarse = data >> 6;o->speed[SUSTAIN] = data & 31;_SetStep(c,o);_SetRates(c,o);break;
        case 5: {
            const int level = data >> 4;
            o->sustain = (level == 15) ? 31 << 5 : level << 5;                      // (3dB each, and the last 93)
            o->speed[RELEASE] = (data & 15) * 2 + 1;
            _SetRates(c,o);
            break;
        }
    }
}

/**
 * @brief      Write a register.
 */
void YMWrite(uint8_t reg,uint8_t data) {
    CHANNEL *c = &channels[reg & 7];
    if (reg >= 0x40) { _WriteOperator(c,&c->op[(reg >> 3) & 3],(reg >> 5) - 2,data);return; }
    if (reg >= 0x20) { _WriteChannel(c,(reg >> 3) & 3,data);return; }
    switch (reg) {
        case 0x01:
            ym.stopped = (data & 2) != 0;break;
        case 0x08: {
            static const uint8_t order[4] = { M1,C1,M2,C2 };                        // Not the registers' order
            for (int i = 0;i < 4;i++) _Key(&channels[data & 7].op[order[i]],1,(data >> (3 + i)) & 1);
            break;
        }
        case 0x0F:  ym.noise = data;break;
        case 0x10:  ym.timer = (ym.timer & 3) | (data << 2);break;
        case 0x11:  ym.timer = (ym.timer & 0x3FC) | (data & 3);break;
        case 0x14:
            if ((data & 1) && !(ym.timerControl & 1)) ym.timerLeft = 1024 - ym.timer;
            ym.timerControl = data;break;
        case 0x18:  ym.frequency = data;break;
        case 0x19:  if (data & 0x80) ym.vibrato = data & 0x7F; else ym.tremolo = data;break;
        case 0x1B:  ym.wave = data & 3;break;
    }
}

//
//      Move an envelope.
//
static inline __attribute__((always_inline)) void _Envelope(OPERATOR *o,uint32_t count) {
    const int rate = o->rate[o->state];
    if (rate < 2) return;                                                           // (They never move.)
    uint32_t pattern;
    if (rate < 48) {
        const int shift = 11 - (rate >> 2);
        if ((count & ((1u << shift) - 1)) != 0) return;
        count >>= shift;
        pattern = moves[rate & 3];
    } else {
        pattern = moves[rate - 44];
    }
    const int32_t by = (pattern >> ((count & 7) * 4)) & 15;
    if (o->state == ATTACK) {
        if (rate < 62) o->level += (~o->level * by) >> 4;                           // Quick at first, then slower
        if (o->level <= 0) { o->level = 0;o->state = DECAY; }
    } else {
        o->level += by;
        if (o->level > QUIETEST) o->level = QUIETEST;
    }
    if (o->state == DECAY && o->level >= o->sustain) o->state = SUSTAIN;
}

//
//      Three samples have gone : the LFO moves. (Its frequency has a 4 bit exponent.)
//
static void KEEPINRAM(_LFO)(int samples) {
    const uint8_t old = ym.phase >> 22;
    ym.phase = ym.stopped ? 0 : (ym.phase + (((16 | (ym.frequency & 15)) << (ym.frequency >> 4)) * samples)) & 0x3FFFFFFF;
    const uint8_t p = ym.phase >> 22;
    switch (ym.wave) {
        case 0: ym.am = 255 - p;ym.pm = (int8_t)p;break;                            // Sawtooth
        case 1: ym.am = (p < 128) ? 255 : 0;ym.pm = (p < 128) ? 127 : -128;break;   // Square
        case 2:                                                                     // Triangle
            ym.am = (p < 128) ? 255 - p * 2 : p * 2 - 256;
            ym.pm = (p < 64) ? p * 2 : (p < 192) ? 255 - p * 2 : p * 2 - 512;
            break;
        case 3:                                                                     // Noise
            if (p != old) ym.random = ym.noiseBits ^ (ym.noiseBits >> 8);
            ym.am = ym.random;ym.pm = (int8_t)ym.random;
            break;
    }
    ym.am = (ym.am * ym.tremolo) >> 7;
    ym.pm = (ym.pm * ym.vibrato) >> 7;
}

//
//      The LFO bends a channel's note, if it is to.
//
static inline __attribute__((always_inline)) void _Bend(CHANNEL *c,int32_t pm) {
    if (c->vibrato == 0) return;
    const int32_t bend = (c->vibrato < 6) ? pm >> (6 - c->vibrato) : pm * (1 << (c->vibrato - 5));
    if (bend == c->bend) return;
    c->bend = bend;
    for (int i = 0;i < 4;i++) _SetStep(c,&c->op[i]);
}

//
//      An operator's output : its sine, with its phase changed, and quietened. (Shifts of up to 24.)
//
static inline __attribute__((always_inline)) int32_t _Wave(uint32_t phase,int32_t change,uint32_t quieter) {
    const uint32_t s = logSine[((phase >> 10) + change) & 1023];
    const uint32_t a = (s & 0x7FFF) + quieter;
    const int32_t v = power[a & 255] >> (a >> 8);
    return (s & 0x8000) ? -v : v;
}

#define OP(n,change)    _Wave(phase[n],change,quiet[n])

//
//      Some samples of a channel, for one way of connecting its operators.
//
static inline __attribute__((always_inline)) void _Samples(CHANNEL *c,const uint32_t *quieter,int32_t *out,int samples,int algorithm) {
    uint32_t phase[4] = { c->op[0].phase,c->op[1].phase,c->op[2].phase,c->op[3].phase };
    const uint32_t step[4] = { c->op[0].step,c->op[1].step,c->op[2].step,c->op[3].step };
    const uint32_t quiet[4] = { quieter[0],quieter[1],quieter[2],quieter[3] };
    const int shift = (c->feedback == 0) ? 31 : 10 - c->feedback;                   // (31 leaves only the sign : see below)
    const int32_t some = (c->feedback == 0) ? 0 : -1;
    int32_t last0 = c->last[0],last1 = c->last[1];
    for (const int32_t *end = out + samples;out != end;out++) {
        const int32_t m1 = OP(M1,((last0 + last1) >> shift) & some);
        int32_t m2,c1,sum;
        last0 = last1;last1 = m1;
        switch (algorithm) {
            case 0: c1 = OP(C1,m1 >> 1);m2 = OP(M2,c1 >> 1);sum = OP(C2,m2 >> 1);break;
            case 1: c1 = OP(C1,0);m2 = OP(M2,(m1 + c1) >> 1);sum = OP(C2,m2 >> 1);break;
            case 2: c1 = OP(C1,0);m2 = OP(M2,c1 >> 1);sum = OP(C2,(m1 + m2) >> 1);break;
            case 3: c1 = OP(C1,m1 >> 1);m2 = OP(M2,0);sum = OP(C2,(c1 + m2) >> 1);break;
            case 4: c1 = OP(C1,m1 >> 1);m2 = OP(M2,0);sum = c1 + OP(C2,m2 >> 1);break;
            case 5: sum = OP(C1,m1 >> 1);sum += OP(M2,m1 >> 1);sum += OP(C2,m1 >> 1);break;
            case 6: sum = OP(C1,m1 >> 1);sum += OP(M2,0);sum += OP(C2,0);break;
            default:sum = m1;sum += OP(C1,0);sum += OP(M2,0);sum += OP(C2,0);break;
        }
        *out += sum;
        for (int j = 0;j < 4;j++) phase[j] += step[j];
    }
    c->last[0] = last0;c->last[1] = last1;
    for (int j = 0;j < 4;j++) c->op[j].phase = phase[j];
}

#define SAMPLES(n)      static void KEEPINRAM(_Samples##n)(CHANNEL *c,const uint32_t *quieter,int32_t *out,int samples) { \
                            _Samples(c,quieter,out,samples,n); \
                        }
SAMPLES(0) SAMPLES(1) SAMPLES(2) SAMPLES(3) SAMPLES(4) SAMPLES(5) SAMPLES(6) SAMPLES(7)

static void (*const algorithms[8])(CHANNEL *c,const uint32_t *quieter,int32_t *out,int samples) = {
    _Samples0,_Samples1,_Samples2,_Samples3,_Samples4,_Samples5,_Samples6,_Samples7
};

static void KEEPINRAM(_NoiseBits)(int samples) {                                    // 17 bits, shifted at a rate
    const uint32_t every = 32 - (ym.noise & 31);
    for (ym.noiseCount += samples * 2;ym.noiseCount >= every;ym.noiseCount -= every)
        ym.noiseBits = (ym.noiseBits >> 1) | (((ym.noiseBits ^ (ym.noiseBits >> 3)) & 1) << 16);
}

//
//      Channel 7's C2 can be noise instead. (Its volume is the envelope as it is, not a logarithm.)
//
static void _Noise(CHANNEL *c,uint32_t *quiet,int32_t *out,int samples) {
    const int32_t volume = (QUIETEST - (quiet[C2] >> 2)) << 1;
    quiet[C2] = QUIETEST << 2;
    algorithms[c->algorithm](c,quiet,out,samples);
    for (int i = 0;i < samples;i++) {
        if (i % 3 == 0) _NoiseBits((samples - i < 3) ? samples - i : 3);
        out[i] += (ym.noiseBits & 1) ? -volume : volume;
    }
}

//
//      How many more moves there are until one can change an envelope.
//
static inline __attribute__((always_inline)) int32_t _UntilChange(const OPERATOR *o,uint32_t count) {
    const int rate = o->rate[o->state];
    if (rate < 2 || (o->level == QUIETEST && o->state != ATTACK)) return NEVER;
    if (rate >= 44) return 1;
    const int shift = 11 - (rate >> 2);
    return (((count >> shift) + 1) << shift) - count;
}

static bool _IsHeard(const CHANNEL *c) {
    for (int i = 0;i < 4;i++) if (c->op[i].level < SILENT || c->op[i].state == ATTACK) return true;
    return false;
}

/**
 * @brief      Add a channel's samples to the output.
 *
 * @param[in]  noise  C2 is noise.
 */
static void KEEPINRAM(_Channel)(CHANNEL *c,int32_t *out,int samples,bool noise) {
    if (!_IsHeard(c)) {                                                             // (Their phases are set when next used.)
        c->last[0] = c->last[1] = 0;
        for (int i = 0;i < 4;i++) if (c->op[i].state == RELEASE) c->op[i].level = QUIETEST;
        return;
    }
    const bool trembles = c->tremolo != 0 && ym.tremolo != 0,lfo = trembles || c->vibrato != 0;
    uint32_t count = ym.envelope;
    int third = ym.third,move = 0;
    while (samples > 0) {
        int32_t moves = lfo ? 1 : NEVER;
        uint32_t quiet[4];
        for (int i = 0;i < 4;i++) {
            const OPERATOR *o = &c->op[i];
            const int32_t m = _UntilChange(o,count);
            if (m < moves) moves = m;
            uint32_t q = o->level + o->total;
            if (trembles && o->tremolo) q += ams[move] << (c->tremolo - 1);
            quiet[i] = ((q > QUIETEST) ? QUIETEST : q) << 2;
        }
        int n = moves * 3 - third;
        const bool changes = n <= samples;
        if (!changes) n = samples;
        if (__builtin_expect(noise,0)) _Noise(c,quiet,out,n); else algorithms[c->algorithm](c,quiet,out,n);
        out += n;samples -= n;third = 0;
        if (changes) {
            count += moves;move += moves;
            for (int i = 0;i < 4;i++) _Envelope(&c->op[i],count);
            if (lfo) _Bend(c,pms[move]);
        }
    }
}

//
//      CSM : timer A presses all the keys, for a moment.
//
static void KEEPINRAM(_CSM)(int samples) {
    if (!(ym.timerControl & 1)) return;
    ym.timerLeft -= samples;
    const bool ended = ym.timerLeft <= 0;
    if (ended) ym.timerLeft += 1024 - ym.timer;
    if (!(ym.timerControl & 0x80)) return;
    for (int i = 0;i < CHANNELS * 4;i++) _Key(&channels[i / 4].op[i % 4],KEY_BY_CSM,ended);
}

static inline __attribute__((always_inline)) int16_t _Clamp(int32_t v) {
    return (v > 32767) ? 32767 : (v < -32768) ? -32768 : v;
}

/**
 * @brief      Make some sound.
 *
 * @param      left     Put here, and
 * @param      right    here
 * @param[in]  samples  How many, YM_CLOCK / 64 a second
 */
void KEEPINRAM(YMMake)(int16_t *left,int16_t *right,int samples) {
    static int32_t both[BLOCK],one[2][BLOCK],nowhere[BLOCK];                        // For channels on both sides, one, or none
    while (samples > 0) {
        int n = (samples > BLOCK) ? BLOCK : samples;
        if ((ym.timerControl & 0x80) && n > 3 - ym.third) n = 3 - ym.third;         // (CSM's keys are at any move.)
        const int moves = (ym.third + n) / 3;
        bool lfo = false,sides = false;
        for (int i = 0;i < CHANNELS;i++) {
            lfo = lfo || channels[i].vibrato != 0 || channels[i].tremolo != 0;
            sides = sides || channels[i].left != channels[i].right;
        }
        if (lfo) {
            ams[0] = ym.am;pms[0] = ym.pm;
            for (int i = 1;i <= moves;i++) { _LFO(3);ams[i] = ym.am;pms[i] = ym.pm; }
        } else if (moves != 0) _LFO(moves * 3);
        memset(both,0,n * sizeof(int32_t));
        if (sides) { memset(one[0],0,n * sizeof(int32_t));memset(one[1],0,n * sizeof(int32_t)); }
        const bool noise = (ym.noise & 0x80) != 0;
        for (int i = 0;i < CHANNELS;i++) {
            CHANNEL *c = &channels[i];
            int32_t *out = (c->left && c->right) ? both : c->left ? one[0] : c->right ? one[1] : nowhere;
            _Channel(c,out,n,noise && i == CHANNELS - 1);
        }
        if (sides) for (int i = 0;i < n;i++) { left[i] = _Clamp(both[i] + one[0][i]);right[i] = _Clamp(both[i] + one[1][i]); }
        else for (int i = 0;i < n;i++) left[i] = right[i] = _Clamp(both[i]);
        if (ym.wave == 3) _NoiseBits(n);
        ym.envelope += moves;ym.third = (ym.third + n) % 3;
        if (ym.timerControl & 1) _CSM(n);
        left += n;right += n;samples -= n;
    }
}

/**
 * @brief      Let time go by without making any sound. Only what will be heard later is done : the
 *             envelopes, and the LFO. After half a second not even those.
 */
void YMSkip(int samples) {
    if (samples > YM_CLOCK / YM_CLOCKS_A_SAMPLE / 2) samples = YM_CLOCK / YM_CLOCKS_A_SAMPLE / 2;
    for (int i = samples / 3;i > 0;i--) {
        _LFO(3);_CSM(3);
        ym.envelope++;
        for (int j = 0;j < CHANNELS * 4;j++) _Envelope(&channels[j / 4].op[j % 4],ym.envelope);
    }
}
