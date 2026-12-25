/* GEORGE: the Dragon's sound is a converter with 6 bits, and a single bit.
   Exact samples by DMA (STE, TT, Falcon) while the emulation keeps up; otherwise a tone of the same pitch and loudness.
   Copyright (C) 2026 Francis C Bullen. GPL-2.0-or-later: see LICENSE */
#include "george.h"
#include "app.h"
#include <tos.h>
#include <string.h>

#define RATE 250                /* samples a frame at 12517 Hz */
#define RING 16                 /* frames in the buffer */
static u8 last[16]; static u8 quiet = 1, dma_on, level;
static u8 *ring; static long wpos;
int has_dma;

static void reg(int r, int v) { if (last[r] == (u8)v && r != 13) return; last[r] = (u8)v; if (in_full) ym_out(r, v); else Giaccess(v, r | 128); }
static u8 *dma_at(void)
{
    volatile u8 *d = (volatile u8 *)0xffff8900L; u8 *a, *b;
    do { a = (u8 *)((long)d[9] << 16 | (long)d[11] << 8 | d[13]); b = (u8 *)((long)d[9] << 16 | (long)d[11] << 8 | d[13]); } while ((long)b - (long)a > 64 || b < a);
    return b;
}
static void dma_addr(int r, long a) { volatile u8 *d = (volatile u8 *)0xffff8900L; d[r] = (u8)(a >> 16); d[r + 2] = (u8)(a >> 8); d[r + 4] = (u8)a; }
static long dma_start(void)
{
    volatile u8 *d = (volatile u8 *)0xffff8900L;
    memset(ring, 0, RATE * RING); d[1] = 0; dma_addr(3, (long)ring); dma_addr(0x0f, (long)ring + RATE * RING);
    d[0x21] = 0x81;                                     /* mono, 12517 Hz */
    d[1] = 3; return 0;
}
static long dma_stop(void) { *(volatile u8 *)0xffff8901L = 0; return 0; }
/* this frame's sound as samples, two to three frames ahead of what is heard */
static long dma_frame(void)
{
    long at, gap; int i, k = 0; long t, step = (frame_len << 6) / RATE;
    if (!(*(volatile u8 *)0xffff8901L & 1)) { dma_start(); wpos = RATE * 3; }   /* off: another program or workspace had it */
    at = dma_at() - ring; gap = wpos - at;
    if (gap < 0) gap += RATE * RING;
    if (gap < RATE / 2 || gap > RATE * 6) wpos = (at + RATE * 2) % (RATE * RING);
    for (i = 0, t = 0; i < RATE; i++, t += step)
    {
        while (k < sndn && sndt[k] <= (u16)(t >> 6)) level = sndv[k++] >> 1;
        ring[wpos] = level; if (++wpos == RATE * RING) wpos = 0;
    }
    while (k < sndn) level = sndv[k++] >> 1;
    return 0;
}
static long call(long (*f)(void)) { return in_full ? f() : Supexec(f); }

void sound_init(void)
{
    memset(last, 255, 16);
    if (has_dma && !ring) ring = Mxalloc(RATE * RING, 0);
    if ((long)ring <= 0) { ring = Sversion() < 0 ? 0 : Malloc(RATE * RING); if (!ring) has_dma = 0; }
}
void sound_off(void)
{
    if (dma_on) { call(dma_stop); dma_on = 0; }
    if (!quiet) { reg(8, 0); reg(9, 0); reg(10, 0); reg(7, 0xff); quiet = 1; }
    memset(last, 255, 16);
}
void sound_frame(void)
{
    int i, lo = 255, hi = 0, mid, up = 0, n = 0, tone = 0, vol; u16 first = 0, last_ = 0;
    if (!opt_sound) return;
    if (has_dma && speed >= 97 && opt_limit)
    {
        if (!dma_on) { call(dma_start); dma_on = 1; wpos = RATE * 3; reg(8, 0); }
        call(dma_frame); return;
    }
    if (dma_on) { call(dma_stop); dma_on = 0; }
    for (i = 0; i < sndn; i++) { int v = sndv[i]; if (v < lo) lo = v; if (v > hi) hi = v; }
    if (sndn > 3 && hi - lo > 8)                        /* how often does it pass the middle on its way up? */
    {
        mid = (lo + hi) >> 1; up = sndv[0] > mid;
        for (i = 1; i < sndn; i++)
        {
            int v = sndv[i] > mid;
            if (v && !up) { if (!n) first = sndt[i]; last_ = sndt[i]; n++; }
            up = v;
        }
        if (n > 1) { tone = (int)((long)(u16)(last_ - first) * 9 / (64L * (n - 1))); if (tone > 4095) tone = 4095; }      /* 889 kHz -> 125 kHz */
    }
    if (tone > 3)
    {
        vol = 15; for (i = hi - lo; i < 180 && vol > 5; i += i >> 1) vol--;     /* 3 dB a step */
        reg(0, tone & 255); reg(1, tone >> 8); reg(8, vol - 2); reg(7, 0xfe); quiet = 0;
    }
    else if (!quiet) { reg(8, 0); quiet = 1; }
}
