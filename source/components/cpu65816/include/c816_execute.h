// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c816_execute.h
//      Purpose :   WDC 65C816 CPU emulation core : native and emulation modes, every
//                  opcode, cycle counts to the instruction (not the bus cycle).
//      Date :      21st December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
//      Written from the W65C816S data sheet. Decimal mode works a nibble at a time with
//      the carry between them, N, V and Z from the result.
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Like the 65C02's c02_execute.h (c65-emulator), this is included by ONE C file of the
//      application, after defining how memory is read and written, so the accesses are
//      compiled inline :
//
//          #define C816_READ(address)          ...     (address is a uint32_t, 0-$FFFFFF)
//          #define C816_WRITE(address,data)    ...     (data is a uint8_t)
//          #include "c816_execute.h"
//
//      Optionally C816_FETCH(address), for the instruction bytes (defaults to C816_READ).
//
//      This defines C816Reset() and C816Execute(). The macros must not use c816 : while
//      C816Execute() runs the registers are held in locals.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include "cpu65816.h"

#ifndef C816_READ
#error "Define C816_READ(address) before including c816_execute.h"
#endif
#ifndef C816_WRITE
#error "Define C816_WRITE(address,data) before including c816_execute.h"
#endif
#ifndef C816_FETCH
#define C816_FETCH(address)  C816_READ(address)
#endif
#ifndef KEEPINRAM
#define KEEPINRAM(f)        f
#endif

/**
 * @brief      Reset : emulation mode, interrupts masked, decimal off, the direct page and
 *             banks 0, the stack in page 1, the PC from the vector at $FFFC.
 */
void C816Reset(void) {
    c816.e = true;
    c816.p = C816_P_M | C816_P_X | C816_P_I;
    c816.x &= 0xFF; c816.y &= 0xFF;
    c816.s = 0x100 | (c816.s & 0xFF);
    c816.d = 0; c816.dbr = c816.pbr = 0;
    c816.lines = 0;c816.held = false;
    c816.waiting = c816.stopped = false;
    c816.totalCycles = 0;
    c816.pc = C816_READ(0xFFFC) | (C816_READ(0xFFFD) << 8);
}

//
//      C816_READ_AT and C816_WRITE_AT, if defined, are used in C816Execute() instead. They are also
//      given the cycles left of those asked for, when the instruction started : I/O needs the time.
//      C816_VECTOR(), if defined, is done as an interrupt's vector is read.
//
#ifdef C816_READ_AT
#define RD(ad)          ((uint32_t)C816_READ_AT((uint32_t)(ad) & 0xFFFFFF,cycles - run))
#define WR(ad,v)        do { C816_WRITE_AT((uint32_t)(ad) & 0xFFFFFF,(uint8_t)(v),cycles - run); } while (0)
#else
#define RD(ad)          ((uint32_t)C816_READ((uint32_t)(ad) & 0xFFFFFF))
#define WR(ad,v)        do { C816_WRITE((uint32_t)(ad) & 0xFFFFFF,(uint8_t)(v)); } while (0)
#endif
#ifndef C816_VECTOR
#define C816_VECTOR()
#endif
//
//      A masked IRQ is taken out of c816.lines, so that waiting for one costs nothing, and put back by
//      whatever might unmask it.
//
#define UNHOLD()        { if (__builtin_expect(c816.held,0)) { c816.held = false;c816.lines |= C816_LINE_IRQ; } }
#define FETCH8()        _f8(&pc,pbr)
#define FETCH16()       _f16(&pc,pbr)
#define FETCH24()       _f24(&pc,pbr)

static inline __attribute__((always_inline)) uint32_t _f8(uint32_t *pc,uint32_t pbr) {
    uint32_t v = C816_FETCH(pbr | *pc);
    *pc = (*pc + 1) & 0xFFFF;
    return v;
}
static inline __attribute__((always_inline)) uint32_t _f16(uint32_t *pc,uint32_t pbr) {
    uint32_t v = _f8(pc,pbr);
    return v | (_f8(pc,pbr) << 8);
}
static inline __attribute__((always_inline)) uint32_t _f24(uint32_t *pc,uint32_t pbr) {
    uint32_t v = _f16(pc,pbr);
    return v | (_f8(pc,pbr) << 16);
}

//
//      Flags held separately, each 0 or 1 ; fZ is 1 when Z is set.
//
#define GETP()          ((fN << 7) | (fV << 6) | (fM << 5) | (fX << 4) | (fD << 3) | (fI << 2) | (fZ << 1) | fC)
#define SETP(n)         { uint32_t _p = (n); fN = (_p >> 7) & 1; fV = (_p >> 6) & 1; fM = (_p >> 5) & 1;      \
                          fX = (_p >> 4) & 1; fD = (_p >> 3) & 1; fI = (_p >> 2) & 1; fZ = (_p >> 1) & 1;      \
                          fC = _p & 1; FIXMODE(); }
#define FIXMODE()       { if (e) { fM = fX = 1; } if (fX) { x &= 0xFF; y &= 0xFF; } }
#define NZ8(v)          { fZ = ((v) & 0xFF) == 0; fN = ((v) >> 7) & 1; }
#define NZ16(v)         { fZ = ((v) & 0xFFFF) == 0; fN = ((v) >> 15) & 1; }
#define NZM(v)          { if (fM) NZ8(v) else NZ16(v) }
#define NZX(v)          { if (fX) NZ8(v) else NZ16(v) }

//
//      The direct page : in emulation mode, with its low byte 0, it wraps in the page (as the
//      6502's zero page) ; otherwise in bank 0. A cycle more if the low byte is not 0.
//
#define DPA(o)          ((e && !(d & 0xFF)) ? (d | ((o) & 0xFF)) : ((d + (o)) & 0xFFFF))
#define DPLONG(o)       ((d + (o)) & 0xFFFF)
#define DPC()           cyc += ((d & 0xFF) != 0)
#define CROSS(b,ea)     ((((b) ^ (ea)) >> 8) != 0)
#define IDXR(b,ea)      cyc += (!fX || CROSS(b,ea))                                 // Indexed read : page, or 16 bit index

//
//      Addressing modes : each sets ea, and wm (the mask the second byte's address wraps
//      within : bank 0 for the direct page and stack, the whole space otherwise).
//
#define M_DP            { uint32_t _o = FETCH8(); ea = DPA(_o); wm = 0xFFFF; DPC(); }
#define M_DPX           { uint32_t _o = FETCH8(); ea = DPA(_o + x); wm = 0xFFFF; DPC(); }
#define M_DPY           { uint32_t _o = FETCH8(); ea = DPA(_o + y); wm = 0xFFFF; DPC(); }
#define M_DPI           { uint32_t _o = FETCH8(); ea = dbr | RD(DPA(_o)) | (RD(DPA(_o + 1)) << 8); wm = 0xFFFFFF; DPC(); }
#define M_DPXI          { uint32_t _o = FETCH8() + x; ea = dbr | RD(DPA(_o)) | (RD(DPA(_o + 1)) << 8); wm = 0xFFFFFF; DPC(); }
#define M_DPIY(rd)      { uint32_t _o = FETCH8(); uint32_t _b = dbr | RD(DPA(_o)) | (RD(DPA(_o + 1)) << 8);               \
                          ea = (_b + y) & 0xFFFFFF; wm = 0xFFFFFF; DPC(); if (rd) IDXR(_b,ea); }
#define M_DPIL          { uint32_t _o = FETCH8(); ea = RD(DPLONG(_o)) | (RD(DPLONG(_o + 1)) << 8) | (RD(DPLONG(_o + 2)) << 16); \
                          wm = 0xFFFFFF; DPC(); }
#define M_DPILY         { M_DPIL; ea = (ea + y) & 0xFFFFFF; }
#define M_ABS           { ea = dbr | FETCH16(); wm = 0xFFFFFF; }
#define M_ABSX(rd)      { uint32_t _b = dbr | FETCH16(); ea = (_b + x) & 0xFFFFFF; wm = 0xFFFFFF; if (rd) IDXR(_b,ea); }
#define M_ABSY(rd)      { uint32_t _b = dbr | FETCH16(); ea = (_b + y) & 0xFFFFFF; wm = 0xFFFFFF; if (rd) IDXR(_b,ea); }
#define M_LONG          { ea = FETCH24(); wm = 0xFFFFFF; }
#define M_LONGX         { ea = (FETCH24() + x) & 0xFFFFFF; wm = 0xFFFFFF; }
#define M_SR            { ea = (s + FETCH8()) & 0xFFFF; wm = 0xFFFF; }
#define M_SRIY          { uint32_t _p = (s + FETCH8()) & 0xFFFF;                                                          \
                          ea = ((dbr | RD(_p) | (RD((_p + 1) & 0xFFFF) << 8)) + y) & 0xFFFFFF; wm = 0xFFFFFF; }

//
//      Data, 8 or 16 bits by M (accumulator) or X (index).
//
#define LD8()           RD(ea)
#define LD16()          (RD(ea) | (RD((ea + 1) & wm) << 8))
#define LDM()           (fM ? LD8() : (cyc++,LD16()))
#define LDX()           (fX ? LD8() : (cyc++,LD16()))
#define ST16(v)         { uint32_t _v = (v); WR(ea,_v); WR((ea + 1) & wm,_v >> 8); }
#define STM(v)          { if (fM) WR(ea,(v)); else { cyc++; ST16(v); } }
#define STX(v)          { if (fX) WR(ea,(v)); else { cyc++; ST16(v); } }
#define IMMM()          (fM ? FETCH8() : (cyc++,FETCH16()))
#define IMMX()          (fX ? FETCH8() : (cyc++,FETCH16()))

//
//      The stack, in bank 0. In emulation mode it stays in page 1, but for the 65C816's own
//      instructions (PEA, PEI, PER, PHD, PLD, JSL, RTL, JSR (a,x)), whose pushes and pulls go
//      where S takes them, page 1 being put back at the end ("N" versions).
//
#define SDEC()          s = e ? (0x100 | ((s - 1) & 0xFF)) : ((s - 1) & 0xFFFF)
#define SINC()          s = e ? (0x100 | ((s + 1) & 0xFF)) : ((s + 1) & 0xFFFF)
#define PUSH8(v)        { WR(s,(v)); SDEC(); }
#define PULL8(r)        { SINC(); r = RD(s); }
#define PUSH16(v)       { uint32_t _w = (v); PUSH8(_w >> 8); PUSH8(_w & 0xFF); }
#define PULL16(r)       { uint32_t _l,_h; PULL8(_l); PULL8(_h); r = _l | (_h << 8); }
#define PUSHN8(v)       { WR(s,(v)); s = (s - 1) & 0xFFFF; }
#define PULLN8(r)       { s = (s + 1) & 0xFFFF; r = RD(s); }
#define PUSHN16(v)      { uint32_t _w = (v); PUSHN8(_w >> 8); PUSHN8(_w & 0xFF); }
#define PULLN16(r)      { uint32_t _l,_h; PULLN8(_l); PULLN8(_h); r = _l | (_h << 8); }
#define NEWSTACKDONE()  { if (e) s = 0x100 | (s & 0xFF); }

//
//      Branches : a cycle more if taken, and in emulation mode another to a different page.
//
#define BRANCH(cond) {                                                                                      \
    uint32_t _o = FETCH8();                                                                                 \
    if (cond) {                                                                                             \
        uint32_t _t = (pc + (int8_t)_o) & 0xFFFF;                                                           \
        cyc += 1 + (e && CROSS(pc,_t));                                                                     \
        pc = _t;                                                                                            \
    }                                                                                                       \
}

//
//      Arithmetic, 8 or 16 bits.
//
//
//      Decimal mode is rare : it is done out of line (and in flash), so the many copies of
//      ADC and SBC (one an addressing mode) stay small.
//
static __attribute__((noinline)) uint32_t _C816DecimalADC(uint32_t a,uint32_t m,uint32_t *c,uint32_t *v,bool m8) {
    uint32_t r,k;
    if (m8) {
        uint32_t a8 = a & 0xFF;
        r = (a8 & 0x0F) + (m & 0x0F) + *c; if (r > 0x09) { r += 0x06; } k = r > 0x0F;
        r = (a8 & 0xF0) + (m & 0xF0) + (k << 4) + (r & 0x0F);
        *v = ((~(a8 ^ m) & (a8 ^ r)) >> 7) & 1;
        if (r > 0x9F) r += 0x60;
        *c = r > 0xFF;
        return (a & 0xFF00) | (r & 0xFF);
    }
    r = (a & 0x000F) + (m & 0x000F) + *c; if (r > 0x0009) { r += 0x0006; } k = r > 0x000F;
    r = (a & 0x00F0) + (m & 0x00F0) + (k << 4) + (r & 0x000F);
    if (r > 0x009F) { r += 0x0060; } k = r > 0x00FF;
    r = (a & 0x0F00) + (m & 0x0F00) + (k << 8) + (r & 0x00FF);
    if (r > 0x09FF) { r += 0x0600; } k = r > 0x0FFF;
    r = (a & 0xF000) + (m & 0xF000) + (k << 12) + (r & 0x0FFF);
    *v = ((~(a ^ m) & (a ^ r)) >> 15) & 1;
    if (r > 0x9FFF) r += 0x6000;
    *c = r > 0xFFFF;
    return r & 0xFFFF;
}

static __attribute__((noinline)) uint32_t _C816DecimalSBC(uint32_t a,uint32_t n,uint32_t *c,uint32_t *v,bool m8) {
    int32_t r,t,m;                                                     /* signed : the adjust can go below 0 */
    uint32_t k;
    if (m8) {
        int32_t a8 = a & 0xFF; m = n ^ 0xFF;
        t = (a8 & 0x0F) + (m & 0x0F) + *c; if (t <= 0x0F) { t -= 0x06; } k = t > 0x0F;
        r = (a8 & 0xF0) + (m & 0xF0) + (k << 4) + (t & 0x0F);
        *v = ((~(a8 ^ m) & (a8 ^ r)) >> 7) & 1;
        if (r <= 0xFF) r -= 0x60;
        *c = r > 0xFF;
        return (a & 0xFF00) | (r & 0xFF);
    }
    m = n ^ 0xFFFF;
    t = (a & 0x000F) + (m & 0x000F) + *c; if (t <= 0x000F) { t -= 0x0006; } k = t > 0x000F;
    t = (a & 0x00F0) + (m & 0x00F0) + (k << 4) + (t & 0x000F);
    if (t <= 0x00FF) { t -= 0x0060; } k = t > 0x00FF;
    t = (a & 0x0F00) + (m & 0x0F00) + (k << 8) + (t & 0x00FF);
    if (t <= 0x0FFF) { t -= 0x0600; } k = t > 0x0FFF;
    r = (a & 0xF000) + (m & 0xF000) + (k << 12) + (t & 0x0FFF);
    *v = ((~((int32_t)a ^ m) & ((int32_t)a ^ r)) >> 15) & 1;
    if (r <= 0xFFFF) r -= 0x6000;
    *c = r > 0xFFFF;
    return r & 0xFFFF;
}

#define ADC(n) {                                                                                            \
    uint32_t _m = (n),_r;                                                                                   \
    if (fD) {                                                                                               \
        uint32_t _c = fC,_v; a = _C816DecimalADC(a,_m,&_c,&_v,fM); fC = _c; fV = _v;                        \
        if (fM) { NZ8(a); } else { NZ16(a); }                                                               \
    } else if (fM) {                                                                                        \
        uint32_t _a = a & 0xFF; _r = _a + _m + fC;                                                          \
        fV = ((~(_a ^ _m) & (_a ^ _r)) >> 7) & 1;                                                           \
        fC = _r > 0xFF; a = (a & 0xFF00) | (_r & 0xFF); NZ8(_r);                                            \
    } else {                                                                                                \
        _r = a + _m + fC;                                                                                   \
        fV = ((~(a ^ _m) & (a ^ _r)) >> 15) & 1;                                                            \
        fC = _r > 0xFFFF; a = _r & 0xFFFF; NZ16(a);                                                         \
    }                                                                                                       \
}

#define SBC(n) {                                                                                            \
    uint32_t _n = (n),_r;                                                                                   \
    if (fD) {                                                                                               \
        uint32_t _c = fC,_v; a = _C816DecimalSBC(a,_n,&_c,&_v,fM); fC = _c; fV = _v;                        \
        if (fM) { NZ8(a); } else { NZ16(a); }                                                               \
    } else if (fM) {                                                                                        \
        uint32_t _a = a & 0xFF,_m = _n ^ 0xFF; _r = _a + _m + fC;                                           \
        fV = ((~(_a ^ _m) & (_a ^ _r)) >> 7) & 1;                                                           \
        fC = _r > 0xFF; a = (a & 0xFF00) | (_r & 0xFF); NZ8(_r);                                            \
    } else {                                                                                                \
        uint32_t _m = _n ^ 0xFFFF; _r = a + _m + fC;                                                        \
        fV = ((~(a ^ _m) & (a ^ _r)) >> 15) & 1;                                                            \
        fC = _r > 0xFFFF; a = _r & 0xFFFF; NZ16(a);                                                         \
    }                                                                                                       \
}

#define SETA(r)         { if (fM) { a = (a & 0xFF00) | ((r) & 0xFF); NZ8(a); } else { a = (r) & 0xFFFF; NZ16(a); } }
#define OP_ORA(v)       SETA(a | (v))
#define OP_AND(v)       SETA(a & (v))
#define OP_EOR(v)       SETA(a ^ (v))
#define OP_ADC(v)       ADC(v)
#define OP_SBC(v)       SBC(v)
#define CMPW(r,v,is8)   { uint32_t _r = (is8) ? ((r) & 0xFF) : (r),_t = _r - (v); fC = _r >= (v);         \
                          if (is8) NZ8(_t) else NZ16(_t); }
#define OP_CMP(v)       CMPW(a,v,fM)
#define OP_LDA(v)       SETA(v)
#define OP_BIT(v)       { uint32_t _v = (v); if (fM) { fN = (_v >> 7) & 1; fV = (_v >> 6) & 1; fZ = (a & _v & 0xFF) == 0; } \
                          else { fN = (_v >> 15) & 1; fV = (_v >> 14) & 1; fZ = (a & _v) == 0; } }

//
//      Shifts and the read-modify-write instructions, on m (8 or 16 bits by M).
//
#define OP_ASL          { if (fM) { fC = (m >> 7) & 1; m = (m << 1) & 0xFF; NZ8(m); } else { fC = m >> 15; m = (m << 1) & 0xFFFF; NZ16(m); } }
#define OP_LSR          { fC = m & 1; m >>= 1; NZM(m); }
#define OP_ROL          { if (fM) { m = (m << 1) | fC; fC = m >> 8; m &= 0xFF; NZ8(m); } else { m = (m << 1) | fC; fC = m >> 16; m &= 0xFFFF; NZ16(m); } }
#define OP_ROR          { if (fM) { m |= fC << 8; } else { m |= fC << 16; } fC = m & 1; m >>= 1; NZM(m); }
#define OP_INC          { m = (m + 1) & (fM ? 0xFF : 0xFFFF); NZM(m); }
#define OP_DEC          { m = (m - 1) & (fM ? 0xFF : 0xFFFF); NZM(m); }
#define OP_TSB          { fZ = (m & a & (fM ? 0xFF : 0xFFFF)) == 0; m |= a; m &= (fM ? 0xFF : 0xFFFF); }
#define OP_TRB          { fZ = (m & a & (fM ? 0xFF : 0xFFFF)) == 0; m &= ~a; m &= (fM ? 0xFF : 0xFFFF); }
#define RMW(MODE,OP)    { MODE; if (fM) { m = LD8(); OP; WR(ea,m); } else { cyc += 2; m = LD16(); OP; ST16(m); } }
#define ACC(OP)         { if (fM) { m = a & 0xFF; OP; a = (a & 0xFF00) | m; } else { m = a; OP; a = m; } }

#define ALU_GROUP(base,OP)                                                                                  \
    case base+0x01: M_DPXI;     v = LDM(); OP(v); break;                                                    \
    case base+0x03: M_SR;       v = LDM(); OP(v); break;                                                    \
    case base+0x05: M_DP;       v = LDM(); OP(v); break;                                                    \
    case base+0x07: M_DPIL;     v = LDM(); OP(v); break;                                                    \
    case base+0x09: v = IMMM();            OP(v); break;                                                    \
    case base+0x0D: M_ABS;      v = LDM(); OP(v); break;                                                    \
    case base+0x0F: M_LONG;     v = LDM(); OP(v); break;                                                    \
    case base+0x11: M_DPIY(1);  v = LDM(); OP(v); break;                                                    \
    case base+0x12: M_DPI;      v = LDM(); OP(v); break;                                                    \
    case base+0x13: M_SRIY;     v = LDM(); OP(v); break;                                                    \
    case base+0x15: M_DPX;      v = LDM(); OP(v); break;                                                    \
    case base+0x17: M_DPILY;    v = LDM(); OP(v); break;                                                    \
    case base+0x19: M_ABSY(1);  v = LDM(); OP(v); break;                                                    \
    case base+0x1D: M_ABSX(1);  v = LDM(); OP(v); break;                                                    \
    case base+0x1F: M_LONGX;    v = LDM(); OP(v); break;

#define SHIFT_GROUP(base,OP)                                                                                \
    case base+0x06: RMW(M_DP,OP); break;                                                                    \
    case base+0x0A: ACC(OP); break;                                                                         \
    case base+0x0E: RMW(M_ABS,OP); break;                                                                   \
    case base+0x16: RMW(M_DPX,OP); break;                                                                   \
    case base+0x1E: RMW(M_ABSX(0),OP); break;

//
//      Interrupts and BRK / COP : native mode pushes the program bank too (a cycle more).
//
#define INTERRUPT(nativeVector,emulationVector,brk) {                                                       \
    if (!e) { PUSH8(pbr >> 16); cyc++; }                                                                    \
    PUSH16(pc);                                                                                             \
    PUSH8(e ? ((GETP() & ~C816_P_X) | ((brk) ? C816_P_X : 0)) : GETP());                                    \
    fI = 1; fD = 0; pbr = 0;                                                                                \
    C816_VECTOR();                                                                                          \
    { uint32_t _v = e ? (emulationVector) : (nativeVector); pc = RD(_v) | (RD(_v + 1) << 8); }              \
}

//
//      ESP-IDF turns jump tables off (-fno-jump-tables), for code run with the flash's cache off. This isn't,
//      and the switch is far quicker with one. (As c02_execute.h.)
//
#define _C816_JUMPTABLE __attribute__((optimize("jump-tables","tree-switch-conversion")))

/**
 * @brief      Run instructions for (at least) the cycles given, or until stopped.
 *
 * @param[in]  cycles  Cycles to run : at least one instruction is run.
 *
 * @return     Cycles run.
 */
_C816_JUMPTABLE int KEEPINRAM(C816Execute)(int cycles) {
    uint32_t a = c816.a,x = c816.x,y = c816.y,s = c816.s,d = c816.d;
    uint32_t dbr = (uint32_t)c816.dbr << 16,pbr = (uint32_t)c816.pbr << 16,pc = c816.pc;
    bool e = c816.e;
    uint32_t fN,fV,fM,fX,fD,fI,fZ,fC;
    SETP(c816.p);
    int run = 0;
    c816.lines &= ~C816_LINE_STOP;
    UNHOLD();

    if (c816.stopped) return cycles;                                                // STP : nothing until a reset.

    do {
        uint32_t cyc = 0;
        uint8_t lines = c816.lines;
        if (__builtin_expect(lines & (C816_LINE_NMI | C816_LINE_IRQ | C816_LINE_BREAK),0)) {
            if ((lines & C816_LINE_BREAK) && ((int)pc == c816.breakAddress[0] || (int)pc == c816.breakAddress[1])) {
                c816.breakHit = true;break;                                         // Before running it
            }                                                                       // Interrupts, between instructions.
            if (lines & C816_LINE_NMI) {
                c816.lines &= ~C816_LINE_NMI;
                c816.waiting = false;
                cyc = 7;
                INTERRUPT(0xFFEA,0xFFFA,0);
            } else if ((lines & C816_LINE_IRQ) == 0) {
            } else if (!fI) {
                c816.waiting = false;
                cyc = 7;
                INTERRUPT(0xFFEE,0xFFFE,0);
            } else {
                c816.waiting = false;                                               // WAI ends even if IRQ is masked.
                c816.held = true;c816.lines &= ~C816_LINE_IRQ;
            }
        }
        if (c816.waiting) {                                                         // WAI : nothing until an interrupt.
            run = cycles;
            break;
        }
        if (cyc == 0) {
            uint32_t op = C816_FETCH(pbr | pc);
            pc = (pc + 1) & 0xFFFF;
            uint32_t ea = 0,wm = 0xFFFFFF,v,m;
            cyc = c816Cycles[op];
            switch (op) {
                ALU_GROUP(0x00,OP_ORA)
                ALU_GROUP(0x20,OP_AND)
                ALU_GROUP(0x40,OP_EOR)
                ALU_GROUP(0x60,OP_ADC)
                ALU_GROUP(0xA0,OP_LDA)
                ALU_GROUP(0xC0,OP_CMP)
                ALU_GROUP(0xE0,OP_SBC)
                SHIFT_GROUP(0x00,OP_ASL)
                SHIFT_GROUP(0x20,OP_ROL)
                SHIFT_GROUP(0x40,OP_LSR)
                SHIFT_GROUP(0x60,OP_ROR)
                //
                //      STA (every mode but immediate), STX, STY, STZ.
                //
                case 0x81: M_DPXI;    STM(a); break;
                case 0x83: M_SR;      STM(a); break;
                case 0x85: M_DP;      STM(a); break;
                case 0x87: M_DPIL;    STM(a); break;
                case 0x8D: M_ABS;     STM(a); break;
                case 0x8F: M_LONG;    STM(a); break;
                case 0x91: M_DPIY(0); STM(a); break;
                case 0x92: M_DPI;     STM(a); break;
                case 0x93: M_SRIY;    STM(a); break;
                case 0x95: M_DPX;     STM(a); break;
                case 0x97: M_DPILY;   STM(a); break;
                case 0x99: M_ABSY(0); STM(a); break;
                case 0x9D: M_ABSX(0); STM(a); break;
                case 0x9F: M_LONGX;   STM(a); break;
                case 0x84: M_DP;      STX(y); break;
                case 0x8C: M_ABS;     STX(y); break;
                case 0x94: M_DPX;     STX(y); break;
                case 0x86: M_DP;      STX(x); break;
                case 0x8E: M_ABS;     STX(x); break;
                case 0x96: M_DPY;     STX(x); break;
                case 0x64: M_DP;      STM(0); break;
                case 0x74: M_DPX;     STM(0); break;
                case 0x9C: M_ABS;     STM(0); break;
                case 0x9E: M_ABSX(0); STM(0); break;
                //
                //      LDX, LDY, CPX, CPY.
                //
                case 0xA2: x = IMMX();                  NZX(x); break;
                case 0xA6: M_DP;      x = LDX();        NZX(x); break;
                case 0xAE: M_ABS;     x = LDX();        NZX(x); break;
                case 0xB6: M_DPY;     x = LDX();        NZX(x); break;
                case 0xBE: M_ABSY(1); x = LDX();        NZX(x); break;
                case 0xA0: y = IMMX();                  NZX(y); break;
                case 0xA4: M_DP;      y = LDX();        NZX(y); break;
                case 0xAC: M_ABS;     y = LDX();        NZX(y); break;
                case 0xB4: M_DPX;     y = LDX();        NZX(y); break;
                case 0xBC: M_ABSX(1); y = LDX();        NZX(y); break;
                case 0xE0: v = IMMX();                  CMPW(x,v,fX); break;
                case 0xE4: M_DP;      v = LDX();        CMPW(x,v,fX); break;
                case 0xEC: M_ABS;     v = LDX();        CMPW(x,v,fX); break;
                case 0xC0: v = IMMX();                  CMPW(y,v,fX); break;
                case 0xC4: M_DP;      v = LDX();        CMPW(y,v,fX); break;
                case 0xCC: M_ABS;     v = LDX();        CMPW(y,v,fX); break;
                //
                //      BIT, TSB, TRB, INC, DEC.
                //
                case 0x89: v = IMMM(); fZ = (a & v & (fM ? 0xFF : 0xFFFF)) == 0; break;  // (Z only)
                case 0x24: M_DP;      v = LDM(); OP_BIT(v); break;
                case 0x2C: M_ABS;     v = LDM(); OP_BIT(v); break;
                case 0x34: M_DPX;     v = LDM(); OP_BIT(v); break;
                case 0x3C: M_ABSX(1); v = LDM(); OP_BIT(v); break;
                case 0x04: RMW(M_DP,OP_TSB); break;
                case 0x0C: RMW(M_ABS,OP_TSB); break;
                case 0x14: RMW(M_DP,OP_TRB); break;
                case 0x1C: RMW(M_ABS,OP_TRB); break;
                case 0xE6: RMW(M_DP,OP_INC); break;
                case 0xEE: RMW(M_ABS,OP_INC); break;
                case 0xF6: RMW(M_DPX,OP_INC); break;
                case 0xFE: RMW(M_ABSX(0),OP_INC); break;
                case 0x1A: ACC(OP_INC); break;
                case 0xC6: RMW(M_DP,OP_DEC); break;
                case 0xCE: RMW(M_ABS,OP_DEC); break;
                case 0xD6: RMW(M_DPX,OP_DEC); break;
                case 0xDE: RMW(M_ABSX(0),OP_DEC); break;
                case 0x3A: ACC(OP_DEC); break;
                case 0xE8: x = (x + 1) & (fX ? 0xFF : 0xFFFF); NZX(x); break;
                case 0xCA: x = (x - 1) & (fX ? 0xFF : 0xFFFF); NZX(x); break;
                case 0xC8: y = (y + 1) & (fX ? 0xFF : 0xFFFF); NZX(y); break;
                case 0x88: y = (y - 1) & (fX ? 0xFF : 0xFFFF); NZX(y); break;
                //
                //      Transfers.
                //
                case 0xAA: x = fX ? (a & 0xFF) : a; NZX(x); break;                  // TAX
                case 0xA8: y = fX ? (a & 0xFF) : a; NZX(y); break;                  // TAY
                case 0x8A: SETA(x); break;                                          // TXA
                case 0x98: SETA(y); break;                                          // TYA
                case 0x9B: y = x; NZX(y); break;                                    // TXY
                case 0xBB: x = y; NZX(x); break;                                    // TYX
                case 0xBA: x = fX ? (s & 0xFF) : s; NZX(x); break;                  // TSX
                case 0x9A: s = e ? (0x100 | (x & 0xFF)) : x; break;                 // TXS
                case 0x1B: s = e ? (0x100 | (a & 0xFF)) : a; break;                 // TCS
                case 0x3B: a = s; NZ16(a); break;                                   // TSC
                case 0x5B: d = a; NZ16(d); break;                                   // TCD
                case 0x7B: a = d; NZ16(a); break;                                   // TDC
                case 0xEB: a = ((a >> 8) | (a << 8)) & 0xFFFF; NZ8(a); break;       // XBA
                //
                //      Flags, modes.
                //
                case 0x18: fC = 0; break;
                case 0x38: fC = 1; break;
                case 0x58: fI = 0; UNHOLD(); break;
                case 0x78: fI = 1; break;
                case 0xB8: fV = 0; break;
                case 0xD8: fD = 0; break;
                case 0xF8: fD = 1; break;
                case 0xC2: v = FETCH8(); SETP(GETP() & ~v); UNHOLD(); break;        // REP
                case 0xE2: v = FETCH8(); SETP(GETP() | v); break;                   // SEP
                case 0xFB: {                                                        // XCE
                    bool ne = fC; fC = e; e = ne;
                    if (e) { s = 0x100 | (s & 0xFF); }
                    FIXMODE();
                    break;
                }
                //
                //      The stack.
                //
                case 0x48: if (fM) { PUSH8(a); } else { cyc++; PUSH16(a); } break;  // PHA
                case 0xDA: if (fX) { PUSH8(x); } else { cyc++; PUSH16(x); } break;  // PHX
                case 0x5A: if (fX) { PUSH8(y); } else { cyc++; PUSH16(y); } break;  // PHY
                case 0x68: if (fM) { PULL8(v); SETA(v); } else { cyc++; PULL16(v); SETA(v); } break;  // PLA
                case 0xFA: if (fX) { PULL8(x); } else { cyc++; PULL16(x); } NZX(x); break;          // PLX
                case 0x7A: if (fX) { PULL8(y); } else { cyc++; PULL16(y); } NZX(y); break;          // PLY
                case 0x08: PUSH8(GETP() | (e ? C816_P_X : 0)); break;               // PHP (B set in emulation)
                case 0x28: PULL8(v); SETP(v); UNHOLD(); break;                      // PLP
                case 0x8B: PUSH8(dbr >> 16); break;                                 // PHB
                case 0x4B: PUSH8(pbr >> 16); break;                                 // PHK
                case 0xAB: PULLN8(v); NEWSTACKDONE(); dbr = v << 16; NZ8(v); break; // PLB
                case 0x0B: PUSHN16(d); NEWSTACKDONE(); break;                       // PHD
                case 0x2B: PULLN16(d); NEWSTACKDONE(); NZ16(d); break;              // PLD
                case 0xF4: v = FETCH16(); PUSHN16(v); NEWSTACKDONE(); break;        // PEA
                case 0xD4: { uint32_t _o = FETCH8(); DPC();                         // PEI
                             v = RD(DPLONG(_o)) | (RD(DPLONG(_o + 1)) << 8);
                             PUSHN16(v); NEWSTACKDONE(); break; }
                case 0x62: v = FETCH16(); PUSHN16((pc + v) & 0xFFFF); NEWSTACKDONE(); break;  // PER
                //
                //      Jumps, calls, returns.
                //
                case 0x4C: pc = FETCH16(); break;                                   // JMP a
                case 0x5C: v = FETCH24(); pc = v & 0xFFFF; pbr = v & 0xFF0000; break;   // JML al
                case 0x6C: v = FETCH16(); pc = RD(v) | (RD((v + 1) & 0xFFFF) << 8); break;   // JMP (a)
                case 0x7C: v = (FETCH16() + x) & 0xFFFF;                            // JMP (a,x)
                           pc = RD(pbr | v) | (RD(pbr | ((v + 1) & 0xFFFF)) << 8); break;
                case 0xDC: v = FETCH16();                                           // JML [a]
                           pc = RD(v) | (RD((v + 1) & 0xFFFF) << 8); pbr = RD((v + 2) & 0xFFFF) << 16; break;
                case 0x20: v = FETCH16(); PUSH16((pc - 1) & 0xFFFF); pc = v; break; // JSR a
                case 0xFC: { uint32_t _l = FETCH8();                                // JSR (a,x)
                             PUSHN16((pc) & 0xFFFF);
                             uint32_t _p = ((_l | (C816_FETCH(pbr | pc) << 8)) + x) & 0xFFFF;
                             pc = RD(pbr | _p) | (RD(pbr | ((_p + 1) & 0xFFFF)) << 8);
                             NEWSTACKDONE(); break; }
                case 0x22: { uint32_t _t = FETCH16();                               // JSL al
                             PUSHN8(pbr >> 16);
                             uint32_t _b = FETCH8();
                             PUSHN16((pc - 1) & 0xFFFF);
                             pc = _t; pbr = _b << 16; NEWSTACKDONE(); break; }
                case 0x60: PULL16(pc); pc = (pc + 1) & 0xFFFF; break;               // RTS
                case 0x6B: PULLN16(pc); pc = (pc + 1) & 0xFFFF; PULLN8(v); pbr = v << 16; NEWSTACKDONE(); break;  // RTL
                case 0x40: PULL8(v); SETP(v); UNHOLD();                             // RTI
                           PULL16(pc);
                           if (!e) { PULL8(v); pbr = v << 16; cyc++; }
                           break;
                //
                //      Branches.
                //
                case 0x10: BRANCH(!fN); break;
                case 0x30: BRANCH(fN); break;
                case 0x50: BRANCH(!fV); break;
                case 0x70: BRANCH(fV); break;
                case 0x90: BRANCH(!fC); break;
                case 0xB0: BRANCH(fC); break;
                case 0xD0: BRANCH(!fZ); break;
                case 0xF0: BRANCH(fZ); break;
                case 0x80: BRANCH(1); break;                                        // BRA
                case 0x82: v = FETCH16(); pc = (pc + v) & 0xFFFF; break;            // BRL
                //
                //      Block moves : a byte each time, the instruction run again until C is $FFFF.
                //
                case 0x54: case 0x44: {                                             // MVN, MVP
                    uint32_t _dst = FETCH8(),_src = FETCH8();
                    dbr = _dst << 16;
                    WR(dbr | y,RD((_src << 16) | x));
                    uint32_t _im = fX ? 0xFF : 0xFFFF;
                    if (op == 0x54) { x = (x + 1) & _im; y = (y + 1) & _im; }
                    else { x = (x - 1) & _im; y = (y - 1) & _im; }
                    a = (a - 1) & 0xFFFF;
                    if (a != 0xFFFF) pc = (pc - 3) & 0xFFFF;
                    break;
                }
                //
                //      Interrupts, and the rest.
                //
                case 0x00: pc = (pc + 1) & 0xFFFF; INTERRUPT(0xFFE6,0xFFFE,1); break;   // BRK
                case 0x02: pc = (pc + 1) & 0xFFFF; INTERRUPT(0xFFE4,0xFFF4,1); break;   // COP
                case 0xCB: c816.waiting = true; UNHOLD(); break;                    // WAI
                case 0xDB: c816.stopped = true; break;                              // STP
                case 0x42: pc = (pc + 1) & 0xFFFF; break;                           // WDM (2 bytes)
                case 0xEA: break;                                                   // NOP
            }
        }
        run += cyc;
        if (c816.stopped) { run = (run < cycles) ? cycles : run; break; }
    } while (run < cycles && !(c816.lines & C816_LINE_STOP));

    c816.a = a; c816.x = x; c816.y = y; c816.s = s; c816.d = d;
    c816.dbr = dbr >> 16; c816.pbr = pbr >> 16; c816.pc = pc; c816.e = e;
    c816.p = GETP() | (e ? (C816_P_M | C816_P_X) : 0);
    c816.totalCycles += run;
    return run;
}

#undef RD
#undef WR
