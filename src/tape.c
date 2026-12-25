/* GEORGE: tapes. A .CAS file has the bits of a tape, eight to a byte, the first in bit 0. The ROM's routines get them directly;
   programs that listen by themselves hear them: a 1 is one wave of 2400 Hz, a 0 one of 1200 Hz.
   Copyright (C) 2026 Francis C Bullen. GPL-2.0-or-later: see LICENSE */
#include "george.h"
#include <tos.h>

u8 tape_in, tape_moving;
static u8 *tp; static long tn, at;      /* at: a bit */
static long edge; static int half, level;

int tape_bit(void) { int v; if (at >= tn * 8) return -1; v = tp[at >> 3] >> (at & 7) & 1; at++; return v; }
int tape_byte(void) { u8 *p = tp + (at >> 3); int v; if (at + 8 > tn * 8) return -1; v = (p[0] | p[1] << 8) >> (at & 7) & 255; at += 8; return v; }
static int bits(long p, int n) { u8 *b = tp + (p >> 3); long v; if (p + n > tn * 8) return -1; v = (long)b[0] | (long)b[1] << 8 | (long)b[2] << 16; return (int)(v >> (p & 7) & ((1L << n) - 1)); }
/* The ROM looks for some leader when it starts the motor. Files often have hardly any: then the start of a block will do. */
void tape_leader(void)
{
    long p; int n, v;
    for (p = at, n = 0; n < 32000 && (v = bits(p, 16)) >= 0; n++, p++)
        if (v == 0x5555 || v == 0xaaaa || v == 0x003c || v == 0x013c || v == 0xff3c) { at = p; return; }
}
int tape_ear(long t)
{
    while (t >= edge)
    {
        if (at >= tn * 8) return 1;
        level ^= 1; edge += tp[at >> 3] >> (at & 7) & 1 ? 185 : 370;
        half ^= 1; if (!half) at++;
    }
    return level;
}
void tape_frame(long t)
{
    static u8 was;
    if (!tape_in) return;
    if (tape_moving) { if (edge > -100000L) edge -= t; if (edge < -t) edge = 0; }
    was = tape_moving; (void)was;
}
static void traps(int on)                       /* only if this is the ROM that is known */
{
    u8 t = (u8)(on && zpeek(ROM_BIT) == 0x8d && zpeek(ROM_BIT + 1) == 0xea && zpeek(ROM_BYTE) == 0x86 && zpeek(ROM_CSON) == 0x1a);
    tape_trap = t; jit_flush();
}
void tape_rewind(void) { at = 0; edge = 0; half = level = 0; traps(tape_in); }
void tape_close(void) { if (tp) { Mfree(tp); } tp = 0; tape_in = 0; traps(0); }
int tape_open(u8 *p, long n) { tape_close(); tp = p; tn = n; tape_in = 1; tape_rewind(); return 0; }
