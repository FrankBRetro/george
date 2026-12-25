#!/usr/bin/env python3
"""Writes src/ztab.h: mode, cycles, flags used and set, and kind of every 6809 instruction. mktab.py -d FILE BASE FROM TO disassembles.
GEORGE - GPL-2.0-or-later, (c) 2026 Francis C Bullen"""
import sys
C, V, Z, N, H = 1, 2, 4, 8, 16; ALL = 31; NZ = N | Z; NZV = N | Z | V; NZVC = 15
INH, IMM8, IMM16, DIR, IDX, EXT, REL8, REL16, RPAIR, STK = range(10)     # how the operand is given
END, COND, WAIT = 1, 2, 4                                                 # kinds
ILL = ('???', INH, 2, 0, 0, 0)
t = [[ILL] * 256 for _ in range(3)]                                       # plain, after 10, after 11
def put(p, o, n, m, c, u=0, d=0, k=0): t[p][o] = (n, m, c, u, d, k)
# read, change, write: 0x direct, 4x A, 5x B, 6x indexed, 7x extended
RMW = {0: ('NEG', 0, NZVC), 3: ('COM', 0, NZVC), 4: ('LSR', 0, NZ | C), 6: ('ROR', C, NZ | C), 7: ('ASR', 0, NZ | C), 8: ('ASL', 0, NZVC),
       9: ('ROL', C, NZVC), 10: ('DEC', 0, NZV), 12: ('INC', 0, NZV), 13: ('TST', 0, NZV), 15: ('CLR', 0, NZVC)}
for k, (n, u, d) in RMW.items():
    for hi, m, c in ((0, DIR, 6), (0x40, INH, 2), (0x50, INH, 2), (0x60, IDX, 6), (0x70, EXT, 7)):
        put(0, hi | k, n + {0x40: 'A', 0x50: 'B'}.get(hi, ''), m, c, u, d)
for o, m, c in ((0x0e, DIR, 3), (0x6e, IDX, 3), (0x7e, EXT, 4)): put(0, o, 'JMP', m, c, 0, 0, END)
put(0, 0x12, 'NOP', INH, 2); put(0, 0x13, 'SYNC', INH, 4, ALL, 0, END | WAIT); put(0, 0x16, 'LBRA', REL16, 5, 0, 0, END); put(0, 0x17, 'LBSR', REL16, 9, 0, 0, END)
put(0, 0x19, 'DAA', INH, 2, C | H, NZ | C); put(0, 0x1a, 'ORCC', IMM8, 3, ALL, 0); put(0, 0x1c, 'ANDCC', IMM8, 3, ALL, 0, END)
put(0, 0x1d, 'SEX', INH, 2, 0, NZ); put(0, 0x1e, 'EXG', RPAIR, 8); put(0, 0x1f, 'TFR', RPAIR, 6)
BR = 'BRA BRN BHI BLS BCC BCS BNE BEQ BVC BVS BPL BMI BGE BLT BGT BLE'.split()
BU = [0, 0, C | Z, C | Z, C, C, Z, Z, V, V, N, N, N | V, N | V, NZV, NZV]
for i in range(16):
    put(0, 0x20 | i, BR[i], REL8, 3, BU[i], 0, END if i == 0 else 0 if i == 1 else COND)
    if i: put(1, 0x20 | i, 'L' + BR[i], REL16, 5, BU[i], 0, 0 if i == 1 else COND)
put(0, 0x30, 'LEAX', IDX, 4, 0, Z); put(0, 0x31, 'LEAY', IDX, 4, 0, Z); put(0, 0x32, 'LEAS', IDX, 4); put(0, 0x33, 'LEAU', IDX, 4)
for o, n in ((0x34, 'PSHS'), (0x35, 'PULS'), (0x36, 'PSHU'), (0x37, 'PULU')): put(0, o, n, STK, 5)
put(0, 0x39, 'RTS', INH, 5, 0, 0, END); put(0, 0x3a, 'ABX', INH, 3); put(0, 0x3b, 'RTI', INH, 6, ALL, 0, END); put(0, 0x3c, 'CWAI', IMM8, 20, ALL, 0, END | WAIT)
put(0, 0x3d, 'MUL', INH, 11, 0, Z | C); put(0, 0x3f, 'SWI', INH, 19, ALL, 0, END); put(1, 0x3f, 'SWI2', INH, 20, ALL, 0, END); put(2, 0x3f, 'SWI3', INH, 20, ALL, 0, END)
ALU = {0: ('SUB', 0, NZVC), 1: ('CMP', 0, NZVC), 2: ('SBC', C, NZVC), 4: ('AND', 0, NZV), 5: ('BIT', 0, NZV), 6: ('LD', 0, NZV), 7: ('ST', 0, NZV),
       8: ('EOR', 0, NZV), 9: ('ADC', C, ALL), 10: ('OR', 0, NZV), 11: ('ADD', 0, ALL)}
for r, b in (('A', 0x80), ('B', 0xc0)):
    for k, (n, u, d) in ALU.items():
        for hi, m, c in ((0, IMM8, 2), (0x10, DIR, 4), (0x20, IDX, 4), (0x30, EXT, 5)):
            if not (k == 7 and hi == 0): put(0, b | hi | k, n + r, m, c, u, d)
def w16(p, o, n, c, d, imm=True):
    for hi, m, x in ((0, IMM16, 0), (0x10, DIR, 2), (0x20, IDX, 2), (0x30, EXT, 3)):
        if hi or imm: put(p, o | hi, n, m, c + x, 0, d)
w16(0, 0x83, 'SUBD', 4, NZVC); w16(0, 0xc3, 'ADDD', 4, NZVC); w16(0, 0x8c, 'CMPX', 4, NZVC); w16(1, 0x83, 'CMPD', 5, NZVC); w16(1, 0x8c, 'CMPY', 5, NZVC)
w16(2, 0x83, 'CMPU', 5, NZVC); w16(2, 0x8c, 'CMPS', 5, NZVC)
w16(0, 0x8e, 'LDX', 3, NZV); w16(0, 0xce, 'LDU', 3, NZV); w16(0, 0xcc, 'LDD', 3, NZV); w16(1, 0x8e, 'LDY', 4, NZV); w16(1, 0xce, 'LDS', 4, NZV)
w16(0, 0x8f, 'STX', 3, NZV, False); w16(0, 0xcf, 'STU', 3, NZV, False); w16(0, 0xcd, 'STD', 3, NZV, False); w16(1, 0x8f, 'STY', 4, NZV, False); w16(1, 0xcf, 'STS', 4, NZV, False)
put(0, 0x8d, 'BSR', REL8, 7, 0, 0, END)
for o, m, c in ((0x9d, DIR, 7), (0xad, IDX, 7), (0xbd, EXT, 8)): put(0, o, 'JSR', m, c, 0, 0, END)
# indexed: extra bytes and cycles of the 32 kinds with bit 7 set; without it: 5 bits, 1 cycle
IXB = [0, 0, 0, 0, 0, 0, 0, 0, 1, 2, 0, 0, 1, 2, 0, 2]; IXC = [2, 3, 2, 3, 0, 1, 1, 0, 1, 4, 0, 4, 1, 5, 0, 2]
LEN = {INH: 0, IMM8: 1, IMM16: 2, DIR: 1, IDX: 1, EXT: 2, REL8: 1, REL16: 2, RPAIR: 1, STK: 1}
def dis(b, a, base):
    g = lambda i: b[a - base + i]; s8 = lambda v: v - 256 if v > 127 else v; p = 0; n = 0
    while g(n) in (0x10, 0x11) and n < 1: p = g(n) - 0x0f; n += 1
    nm, m, c, u, d, k = t[p][g(n)]; n += 1; x = ''
    if m == IMM8: x = '#$%02X' % g(n)
    elif m == IMM16: x = '#$%04X' % (g(n) << 8 | g(n + 1))
    elif m == DIR: x = '<$%02X' % g(n)
    elif m == EXT: x = '$%04X' % (g(n) << 8 | g(n + 1))
    elif m == REL8: x = '$%04X' % (a + n + 1 + s8(g(n)) & 0xffff)
    elif m == REL16: x = '$%04X' % (a + n + 2 + (g(n) << 8 | g(n + 1)) & 0xffff)
    elif m in (RPAIR, STK): x = '$%02X' % g(n)
    elif m == IDX:
        q = g(n); r = 'XYUS'[q >> 5 & 3]
        if q < 128: v = q & 31; x = '%d,%s' % (v - 32 if v > 15 else v, r)
        else:
            y = q & 15; e = g(n + 1) if IXB[y] else 0; w = e << 8 | g(n + 2) if IXB[y] == 2 else 0
            x = [',%s+', ',%s++', ',-%s', ',--%s', ',%s', 'B,%s', 'A,%s', '?', str(s8(e)) + ',%s', '$%04X' % w + ',%s', '?', 'D,%s', '$%04X' % (a + n + 2 + s8(e) & 0xffff) + ',PCR', '$%04X' % (a + n + 3 + w & 0xffff) + ',PCR', '?', '$%04X' % w][y]
            if '%s' in x: x = x % r
            if q & 16: x = '[' + x + ']'
            n += IXB[y]
    n += LEN[m]; return n, '%-5s %s' % (nm, x)
if __name__ == '__main__' and sys.argv[1] == '-d':
    b = open(sys.argv[2], 'rb').read(); base, a, e = (int(v, 16) for v in sys.argv[3:6])
    while a < e:
        n, s = dis(b, a, base); print('%04X  %-12s %s' % (a, b[a - base:a - base + n].hex(' '), s)); a += n
elif __name__ == '__main__':
    f = open(sys.argv[1], 'w')
    f.write('/* made by tools/mktab.py: do not edit. Each table has 3 x 256 places: plain, after 10, after 11.\n   Flag bits: C 1, V 2, Z 4, N 8 (as in the 68000), H 16 */\n')
    for col, name in ((1, 'mode'), (2, 't'), (3, 'use'), (4, 'def'), (5, 'kind')):
        f.write('const unsigned char m_%s[768] = {\n' % name)
        for p in range(3):
            for i in range(0, 256, 32): f.write('  ' + ','.join(str(r[col]) for r in t[p][i:i + 32]) + ',\n')
        f.write('};\n')
    f.write('const unsigned char ix_len[16] = { %s }, ix_t[16] = { %s };\n' % (', '.join(map(str, IXB)), ', '.join(map(str, IXC))))
