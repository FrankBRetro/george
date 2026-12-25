/* GEORGE without a screen, for the tests: TESTER.TOS file frames [flags]   flags: e exact, s one instruction a block
   Copyright (C) 2026 Francis C Bullen. GPL-2.0-or-later */
#include "../src/george.h"
#include <tos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
void t_begin(void) { }
void t_frame(void) { }          /* the host looks in here */
void t_drawn(void) { }
extern u8 opt_true;
int main(int argc, char **argv)
{
    int i, n = argc > 2 ? atoi(argv[2]) : 100, e, k = argc > 4 ? atoi(argv[4]) : 0; u8 pen[10];
    const char *f = argc > 3 ? argv[3] : "";
    jit_size = 200000; jit_buf = Malloc(jit_size); vbuf = Malloc(32000);
    if (!jit_buf || !vbuf || !mach_init()) { puts("memory"); return 1; }
    video_init(); for (i = 0; i < 10; i++) pen[i] = i < 2 ? i + 2 : i + 6; video_pens(pen, 1); { u16 *w = (u16 *)vbuf; for (i = 0; i < 16000; i++) w[i] = 0; }
    opt_step = strchr(f, 's') != 0; opt_true = opt_exact = opt_step || strchr(f, 'e') != 0;
    opt_apart = strchr(f, 'a') != 0;
    i = rom_load(""); if (!i) { puts("no ROM"); return 1; }
    mach_reset(1);
    if (strcmp(argv[1], "-")) { e = file_open(argv[1]); if (e) { puts(file_error(e)); return 1; } }
    if (strchr(f, 'h')) frame_cut = frame_t * 2 / 5;     /* steady 50 Hz, on a slow machine */
    t_begin();
    for (i = 0; i < n; i++)
    {
        if (k && i > n / 3) { if (k != 99) keys[k / 10] = (i / 10 & 1) << k % 10; if (k == 99) { static long r = 1; int q; if (i % 7 == 0) { r = r * 1103515245L + 12345; for (q = 0; q < 8; q++) keys[q] = 0; keys[r >> 16 & 7] = 1 << (r >> 20 & 7) & 127; if ((keys[2] & 64)) keys[2] = 0; joyx[0] = joyx[1] = r >> 8 & 63; joyy[0] = joyy[1] = r >> 24 & 63; fire = r >> 14 & 3; } } }
        mach_frame(); t_frame(); if (vid_new) video_mode(); video_draw(); t_drawn();
    }
    printf("%ld blocks, %ld flushes, %ld thrown away, %ld volatile\n", jit_blocks, jit_flushes, jit_kills, jit_vols);
    return 0;
}
