/* GEORGE: full screen, in ST low resolution, on the machine's own registers.
   Only the shifter's registers are changed, and put back: TOS and GEM go on using the old screen in memory.
   Copyright (C) 2026 Francis C Bullen. GPL-2.0-or-later: see LICENSE */
#include "george.h"
#include "app.h"
#include <tos.h>
#include <gem.h>

int video_kind, is_sprint; u8 in_full;
#define R8(a)  (*(volatile u8 *)(a))
#define R16(a) (*(volatile u16 *)(a))

/* black, green, yellow, blue, red, buff, cyan, magenta, orange: 4 bits each */
static const u8 rgb[9][3] = { {0,0,0}, {1,15,1}, {15,15,4}, {2,1,11}, {11,1,2}, {15,15,15}, {1,13,7}, {15,2,15}, {15,7,1} };
static u16 colour(int c)
{
    int i; u16 r = 0;
    for (i = 0; i < 3; i++) { int v = rgb[c][i]; r = r << 4 | (video_kind == 1 || video_kind == 3 ? v >> 1 | (v & 1) << 3 : v >> 1); }
    return r;
}
/* Colour 0 is the border, so that it reaches past the 320 x 200; 3 is the ink of text and of the modes with two colours */
static void inks(void)
{
    R16(0xffff8240L) = colour(vborder == 1 ? 1 : vborder == 2 ? 5 : 0);
    R16(0xffff8246L) = colour(!vcss ? 1 : vkind == 0 || vkind == 5 ? 8 : 5);
}

/* ST low on the Falcon, for VGA or for RGB with its frequency. The monitor counts, not the mode: that may be
   one of SpriNTtoMac's own */
static int falcon_low(void)
{
    return VgetMonitor() == 2 ? 0x192 : 0x82 | (int)(VsetMode(-1) & 0x20);
}
/* SpriNT: a workspace for a program that has the machine for itself (its shel_write() mode 57, 6; see sprfull.h).
   Before anything is touched, and when everything is as it was. 0: not possible, and nothing has changed. */
int sprint_full(void)
{
    int mode = 0;
    if (!is_sprint || (Getrez() == 2 && video_kind < 2)) return 0;
    if (video_kind == 3) { mode = falcon_low(); }
    return shel_write(0x57, 6, 0x4000 | mode, "", "");
}
void sprint_back(void) { shel_write(0x57, 6, 0, "", ""); }

int full_run(void)
{
    u8 rep;
    static u16 pal[16]; static long pal2[256]; int i, mode = 0, up = 0; u8 rez = 0, hi = 0, mid = 0, low = 0, wide = 0, fine = 0; u16 ttrez = 0; long sp, back = 0; void *old, *log = 0, *phys = 0; u8 pen[10];
    if (Getrez() == 2 && video_kind < 2) return -1;
    for (i = 0; i < 10; i++) pen[i] = (u8)(i < 2 ? i + 2 : i + 6);
    video_pens(pen, 1); border_fill(0); video_mode(); scr_all(); video_draw();
    sound_off(); sp = Super(0); Vsync(); in_full = 1;
    for (i = 0; i < 16; i++) pal[i] = R16(0xffff8240L + 2 * i);
    if (video_kind == 3)
    {
        for (i = 0; i < 256; i++) pal2[i] = ((volatile long *)0xffff9800L)[i];
        back = VsetMode(-1); log = Logbase(); phys = Physbase();
        mode = falcon_low();
        VsetScreen(log, vbuf, mode); Vsync();
    }
    else
    {
        hi = R8(0xffff8201L); mid = R8(0xffff8203L); rez = R8(0xffff8260L);
        if (video_kind == 2) { ttrez = R16(0xffff8262L); for (i = 0; i < 128; i++) pal2[i] = ((volatile long *)0xffff8400L)[i]; }
        if (video_kind) low = R8(0xffff820dL);
        if (video_kind == 1) { wide = R8(0xffff820fL); fine = R8(0xffff8265L); }
        for (i = 0; i < 16; i++) R16(0xffff8240L + 2 * i) = 0;
        Vsync();
        if (video_kind == 2) R16(0xffff8262L) = 0; else R8(0xffff8260L) = 0;
        if (video_kind == 1) { R8(0xffff820fL) = 0; R8(0xffff8265L) = 0; }
        R8(0xffff8201L) = (u8)((long)vbuf >> 16); R8(0xffff8203L) = (u8)((long)vbuf >> 8);
        if (video_kind) R8(0xffff820dL) = (u8)(long)vbuf;       /* last: the others clear it */
    }
    for (i = 1; i < 16; i++) R16(0xffff8240L + 2 * i) = colour(i >= 8 ? i - 7 : 0);
    inks();
    for (i = 0; i < 128; i++) down[i] = 0;
    joybits = 0; keys_new = 1; leave_full = 0;
    Bconout(4, 0x08);                                   /* the mouse; the joystick in port 1 reports by itself, too */
    old = (void *)Setexc(0x46, ikbd_irq);
    rep = R8(0x484); R8(0x484) = rep & ~2;              /* no key repeat, and nothing left for GEM */
    while (Bconstat(2)) Bconin(2);
    pace_start();
    while (!leave_full)                                 /* F9, F10, Undo or Control-Alternate-Esc */
    {
        if (down[0x42]) { if (!up) { if (tape_in) tape_again(); else mach_reset(1); } up = 1; } else up = 0;      /* F8 */
        if (run_frame()) { if (vid_new) { video_mode(); inks(); } video_draw(); }
        while (opt_limit && ahead() > 0) if (is_sprint && ahead() >= 2) nap();      /* the others may run */
    }
    { long t = now(); while ((down[1] || down[0x43] || down[0x44] || down[0x61]) && now() - t < 200) if (is_sprint) nap(); }
    Setexc(0x46, old);
    R8(0x484) = rep;
    Bconout(4, 0x08);                                   /* the mouse again */
    sound_off();
    for (i = 0; i < 16; i++) R16(0xffff8240L + 2 * i) = 0;
    Vsync();
    if (video_kind == 3)
    {
        VsetScreen(log, phys, (int)back); Vsync();
        for (i = 0; i < 256; i++) ((volatile long *)0xffff9800L)[i] = pal2[i];
    }
    else
    {
        if (video_kind == 2) R16(0xffff8262L) = ttrez; else R8(0xffff8260L) = rez;
        if (video_kind == 1) { R8(0xffff820fL) = wide; R8(0xffff8265L) = fine; }
        R8(0xffff8201L) = hi; R8(0xffff8203L) = mid; if (video_kind) R8(0xffff820dL) = low;
        if (video_kind == 2) for (i = 0; i < 128; i++) ((volatile long *)0xffff8400L)[i] = pal2[i];
    }
    for (i = 0; i < 16; i++) R16(0xffff8240L + 2 * i) = pal[i];
    in_full = 0; Super((void *)sp);
    for (i = 0; i < 128; i++) down[i] = 0;
    joybits = 0; keys_new = 1;
    return 0;
}
