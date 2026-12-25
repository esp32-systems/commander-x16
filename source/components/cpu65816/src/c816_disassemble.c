// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      c816_disassemble.c
//      Purpose :   65C816 disassembler, for the debugger.
//      Date :      24th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Mnemonics are in lower case. How long an immediate value is depends on M and X, so those are
//      given, and changed by a REP or SEP.
//

#include <stdio.h>
#include "cpu65816.h"

//
//      Each instruction is its name, then a letter for its mode. In the mode's text, 1 is replaced with a byte,
//      2 a word, 3 a 24 bit address, r and R a relative one of a byte or word, and s and d MVN's banks.
//
static const char *const modes[26] = {
    ['a' - 'a'] = " $2",        ['b' - 'a'] = " $2,x",      ['c' - 'a'] = " $2,y",      ['d' - 'a'] = " $1",
    ['e' - 'a'] = " $1,x",      ['f' - 'a'] = " $1,y",      ['g' - 'a'] = " ($1,x)",    ['h' - 'a'] = " ($1),y",
    ['i' - 'a'] = "",           ['j' - 'a'] = " ($1)",      ['k' - 'a'] = " [$1]",      ['l' - 'a'] = " [$1],y",
    ['m' - 'a'] = " #",         ['n' - 'a'] = " #",         ['o' - 'a'] = " #$1",       ['p' - 'a'] = " $3",
    ['q' - 'a'] = " $3,x",      ['r' - 'a'] = " $r",        ['s' - 'a'] = " $1,s",      ['t' - 'a'] = " ($1,s),y",
    ['u' - 'a'] = " ($2)",      ['v' - 'a'] = " ($2,x)",    ['w' - 'a'] = " [$2]",      ['x' - 'a'] = " $s,$d",
    ['y' - 'a'] = " $R",        ['z' - 'a'] = " a"
};                                                                                  // m : by M's size, n : by X's

static const char ops[256][5] = {
    "brko","orag","copo","oras","tsbd","orad","asld","orak","phpi","oram","aslz","phdi","tsba","oraa","asla","orap",
    "bplr","orah","oraj","orat","trbd","orae","asle","oral","clci","orac","incz","tcsi","trba","orab","aslb","oraq",
    "jsra","andg","jslp","ands","bitd","andd","rold","andk","plpi","andm","rolz","pldi","bita","anda","rola","andp",
    "bmir","andh","andj","andt","bite","ande","role","andl","seci","andc","decz","tsci","bitb","andb","rolb","andq",
    "rtii","eorg","wdmo","eors","mvpx","eord","lsrd","eork","phai","eorm","lsrz","phki","jmpa","eora","lsra","eorp",
    "bvcr","eorh","eorj","eort","mvnx","eore","lsre","eorl","clii","eorc","phyi","tcdi","jmlp","eorb","lsrb","eorq",
    "rtsi","adcg","pery","adcs","stzd","adcd","rord","adck","plai","adcm","rorz","rtli","jmpu","adca","rora","adcp",
    "bvsr","adch","adcj","adct","stze","adce","rore","adcl","seii","adcc","plyi","tdci","jmpv","adcb","rorb","adcq",
    "brar","stag","brly","stas","styd","stad","stxd","stak","deyi","bitm","txai","phbi","stya","staa","stxa","stap",
    "bccr","stah","staj","stat","stye","stae","stxf","stal","tyai","stac","txsi","txyi","stza","stab","stzb","staq",
    "ldyn","ldag","ldxn","ldas","ldyd","ldad","ldxd","ldak","tayi","ldam","taxi","plbi","ldya","ldaa","ldxa","ldap",
    "bcsr","ldah","ldaj","ldat","ldye","ldae","ldxf","ldal","clvi","ldac","tsxi","tyxi","ldyb","ldab","ldxc","ldaq",
    "cpyn","cmpg","repo","cmps","cpyd","cmpd","decd","cmpk","inyi","cmpm","dexi","waii","cpya","cmpa","deca","cmpp",
    "bner","cmph","cmpj","cmpt","peij","cmpe","dece","cmpl","cldi","cmpc","phxi","stpi","jmlw","cmpb","decb","cmpq",
    "cpxn","sbcg","sepo","sbcs","cpxd","sbcd","incd","sbck","inxi","sbcm","nopi","xbai","cpxa","sbca","inca","sbcp",
    "beqr","sbch","sbcj","sbct","peaa","sbce","ince","sbcl","sedi","sbcc","plxi","xcei","jsrv","sbcb","incb","sbcq"
};

/**
 * @brief      Disassemble one instruction.
 *
 * @param[in]  address  Where it is
 * @param[in]  read     Reads memory (without side effects)
 * @param      p        The status register : M and X are used, and changed by a REP or SEP
 * @param      buffer   The text (at least 24 characters)
 *
 * @return     Its length in bytes.
 */
int C816Disassemble(uint16_t address,uint8_t (*read)(uint16_t),uint8_t *p,char *buffer) {
    const uint8_t op = read(address),b1 = read(address + 1),b2 = read(address + 2),b3 = read(address + 3);
    const unsigned word = b1 | (b2 << 8);
    const char mode = ops[op][3];
    int length = 1;
    char *to = buffer + sprintf(buffer,"%.3s",ops[op]);
    for (const char *t = modes[mode - 'a'];*t != '\0';t++) {
        switch (*t) {
            case '1':   to += sprintf(to,"%02X",b1);length = 2;break;
            case '2':   to += sprintf(to,"%04X",word);length = 3;break;
            case '3':   to += sprintf(to,"%06X",word | (b3 << 16));length = 4;break;
            case 'r':   to += sprintf(to,"%04X",(uint16_t)(address + 2 + (int8_t)b1));length = 2;break;
            case 'R':   to += sprintf(to,"%04X",(uint16_t)(address + 3 + word));length = 3;break;
            case 's':   if (mode == 'x') to += sprintf(to,"%02X",b2); else *to++ = 's';
                        if (mode == 'x') length = 3;
                        break;
            case 'd':   to += sprintf(to,"%02X",b1);break;
            default:    *to++ = *t;break;
        }
    }
    *to = '\0';
    if (mode == 'm' || mode == 'n') {
        const bool small = (*p & (mode == 'm' ? C816_P_M : C816_P_X)) != 0;
        sprintf(to,small ? "$%02X" : "$%04X",small ? b1 : word);
        length = small ? 2 : 3;
    }
    if (op == 0xC2) *p &= ~b1;
    if (op == 0xE2) *p |= b1;
    return length;
}
