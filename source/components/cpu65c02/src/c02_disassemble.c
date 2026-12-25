// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c02_disassemble.c
//      Purpose :   65C02 disassembler (WDC, with RMB SMB BBR BBS WAI STP), for the debugger.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The lengths are those the core (c02_ops.h) runs : the unused opcodes are NOPs of 1, 2
//      or 3 bytes. Relative branches show the address they reach. BRK is shown as one byte.
//      Mnemonics are in lower case.
//
// *******************************************************************************************

#include <stdio.h>
#include "cpu65c02.h"

enum { IMP,ACC,IMM,ZP,ZPX,ZPY,IZX,IZY,IZP,ABS,ABX,ABY,IND,IAX,REL,ZPR };

static const struct { const char name[5];uint8_t mode; } ops[256] = {
    {"brk",0},{"ora",6},{"nop",2},{"nop",0},{"tsb",3},{"ora",3},{"asl",3},{"rmb0",3},
    {"php",0},{"ora",2},{"asl",1},{"nop",0},{"tsb",9},{"ora",9},{"asl",9},{"bbr0",15},
    {"bpl",14},{"ora",7},{"ora",8},{"nop",0},{"trb",3},{"ora",4},{"asl",4},{"rmb1",3},
    {"clc",0},{"ora",11},{"inc",1},{"nop",0},{"trb",9},{"ora",10},{"asl",10},{"bbr1",15},
    {"jsr",9},{"and",6},{"nop",2},{"nop",0},{"bit",3},{"and",3},{"rol",3},{"rmb2",3},
    {"plp",0},{"and",2},{"rol",1},{"nop",0},{"bit",9},{"and",9},{"rol",9},{"bbr2",15},
    {"bmi",14},{"and",7},{"and",8},{"nop",0},{"bit",4},{"and",4},{"rol",4},{"rmb3",3},
    {"sec",0},{"and",11},{"dec",1},{"nop",0},{"bit",10},{"and",10},{"rol",10},{"bbr3",15},
    {"rti",0},{"eor",6},{"nop",2},{"nop",0},{"nop",3},{"eor",3},{"lsr",3},{"rmb4",3},
    {"pha",0},{"eor",2},{"lsr",1},{"nop",0},{"jmp",9},{"eor",9},{"lsr",9},{"bbr4",15},
    {"bvc",14},{"eor",7},{"eor",8},{"nop",0},{"nop",4},{"eor",4},{"lsr",4},{"rmb5",3},
    {"cli",0},{"eor",11},{"phy",0},{"nop",0},{"nop",9},{"eor",10},{"lsr",10},{"bbr5",15},
    {"rts",0},{"adc",6},{"nop",2},{"nop",0},{"stz",3},{"adc",3},{"ror",3},{"rmb6",3},
    {"pla",0},{"adc",2},{"ror",1},{"nop",0},{"jmp",12},{"adc",9},{"ror",9},{"bbr6",15},
    {"bvs",14},{"adc",7},{"adc",8},{"nop",0},{"stz",4},{"adc",4},{"ror",4},{"rmb7",3},
    {"sei",0},{"adc",11},{"ply",0},{"nop",0},{"jmp",13},{"adc",10},{"ror",10},{"bbr7",15},
    {"bra",14},{"sta",6},{"nop",2},{"nop",0},{"sty",3},{"sta",3},{"stx",3},{"smb0",3},
    {"dey",0},{"bit",2},{"txa",0},{"nop",0},{"sty",9},{"sta",9},{"stx",9},{"bbs0",15},
    {"bcc",14},{"sta",7},{"sta",8},{"nop",0},{"sty",4},{"sta",4},{"stx",5},{"smb1",3},
    {"tya",0},{"sta",11},{"txs",0},{"nop",0},{"stz",9},{"sta",10},{"stz",10},{"bbs1",15},
    {"ldy",2},{"lda",6},{"ldx",2},{"nop",0},{"ldy",3},{"lda",3},{"ldx",3},{"smb2",3},
    {"tay",0},{"lda",2},{"tax",0},{"nop",0},{"ldy",9},{"lda",9},{"ldx",9},{"bbs2",15},
    {"bcs",14},{"lda",7},{"lda",8},{"nop",0},{"ldy",4},{"lda",4},{"ldx",5},{"smb3",3},
    {"clv",0},{"lda",11},{"tsx",0},{"nop",0},{"ldy",10},{"lda",10},{"ldx",11},{"bbs3",15},
    {"cpy",2},{"cmp",6},{"nop",2},{"nop",0},{"cpy",3},{"cmp",3},{"dec",3},{"smb4",3},
    {"iny",0},{"cmp",2},{"dex",0},{"wai",0},{"cpy",9},{"cmp",9},{"dec",9},{"bbs4",15},
    {"bne",14},{"cmp",7},{"cmp",8},{"nop",0},{"nop",4},{"cmp",4},{"dec",4},{"smb5",3},
    {"cld",0},{"cmp",11},{"phx",0},{"stp",0},{"nop",9},{"cmp",10},{"dec",10},{"bbs5",15},
    {"cpx",2},{"sbc",6},{"nop",2},{"nop",0},{"cpx",3},{"sbc",3},{"inc",3},{"smb6",3},
    {"inx",0},{"sbc",2},{"nop",0},{"nop",0},{"cpx",9},{"sbc",9},{"inc",9},{"bbs6",15},
    {"beq",14},{"sbc",7},{"sbc",8},{"nop",0},{"nop",4},{"sbc",4},{"inc",4},{"smb7",3},
    {"sed",0},{"sbc",11},{"plx",0},{"nop",0},{"nop",9},{"sbc",10},{"inc",10},{"bbs7",15},
};

static const uint8_t lengths[16] = { 1,1,2,2,2,2,2,2,2,3,3,3,3,3,2,3 };

/**
 * @brief      Disassemble one instruction.
 *
 * @param[in]  address  Where it is
 * @param[in]  read     Reads memory (without side effects)
 * @param      buffer   The text (at least 20 characters)
 *
 * @return     Its length in bytes.
 */
int C02Disassemble(uint16_t address,uint8_t (*read)(uint16_t),char *buffer) {
    uint8_t op = read(address);
    uint8_t b1 = read((uint16_t)(address + 1)),b2 = read((uint16_t)(address + 2));
    uint16_t w = b1 | (b2 << 8);
    const char *n = ops[op].name;
    switch(ops[op].mode) {
        case IMP:   snprintf(buffer,20,"%s",n);break;
        case ACC:   snprintf(buffer,20,"%s a",n);break;
        case IMM:   snprintf(buffer,20,"%s #$%02X",n,b1);break;
        case ZP:    snprintf(buffer,20,"%s $%02X",n,b1);break;
        case ZPX:   snprintf(buffer,20,"%s $%02X,X",n,b1);break;
        case ZPY:   snprintf(buffer,20,"%s $%02X,Y",n,b1);break;
        case IZX:   snprintf(buffer,20,"%s ($%02X,X)",n,b1);break;
        case IZY:   snprintf(buffer,20,"%s ($%02X),Y",n,b1);break;
        case IZP:   snprintf(buffer,20,"%s ($%02X)",n,b1);break;
        case ABS:   snprintf(buffer,20,"%s $%04X",n,w);break;
        case ABX:   snprintf(buffer,20,"%s $%04X,X",n,w);break;
        case ABY:   snprintf(buffer,20,"%s $%04X,Y",n,w);break;
        case IND:   snprintf(buffer,20,"%s ($%04X)",n,w);break;
        case IAX:   snprintf(buffer,20,"%s ($%04X,X)",n,w);break;
        case REL:   snprintf(buffer,20,"%s $%04X",n,(uint16_t)(address + 2 + (int8_t)b1));break;
        case ZPR:   snprintf(buffer,20,"%s $%02X,$%04X",n,b1,(uint16_t)(address + 3 + (int8_t)b2));break;
    }
    return lengths[ops[op].mode];
}
