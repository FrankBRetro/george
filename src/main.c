/* GEORGE: the GEM program: window, menu, files, keyboard and the clock
   Copyright (C) 2026 Francis C Bullen. GPL-2.0-or-later: see LICENSE */
#include "george.h"
#include "app.h"
#include <tos.h>
#include <gem.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#define VERSION "1.0"
u8 opt_limit = 1, opt_pause, opt_sound = 1, opt_joy, opt_arrows, opt_steady; int speed = 0;
static u8 opt_colours, want_full;
static int hidden;                      /* SpriNT: another workspace is shown */
static int vdi, win, planes, npens, menu_on, on_top = 1, quit, app, idle;
static short scr_w, scr_h, cellh; static GRECT desk;
static int scroll_x, scroll_y;
static char home[160], rom32[160], fpath[256], fname[256], msg[300], title[80];
static u8 *shared; static u8 *wide_buf; static int wide_planes;
static MFDB from, screen;
static short work[60];
static short sys_rgb[16][3]; static int pal_set;

/* ---- the clock ---- */
static long next, shown, sec_t, sec_n;
long now(void) { return in_full ? ticks() : Supexec(ticks); }
void pace_start(void) { next = now(); shown = next; sec_t = next; sec_n = 0; }
long ahead(void) { return next - now(); }
/* Steady 50 Hz: a frame gets as much of the 6809's time as this machine has, at least a quarter.
   late: ticks behind the clock. Down quickly and up slowly, so that it settles. */
static void share(long late)
{
    if (!opt_steady || !opt_limit)
    {
        frame_cut = 0; return;
    }
    if (!frame_cut || frame_cut > frame_t) frame_cut = frame_t;
    if (late > 1) frame_cut -= frame_cut >> 5; else if (late <= 0) frame_cut += frame_t >> 7;
    if (frame_cut > frame_t) frame_cut = frame_t;
    if (frame_cut < frame_t >> 2) frame_cut = frame_t >> 2;
}
int run_frame(void)
{
    long t; int draw;
    if (keys_new) { keys_new = 0; keys_update(); }
    mach_frame(); sound_frame();
    next += 4; sec_n++; t = now();
    if (t - next > 100)                                 /* it stood still, behind another workspace perhaps: the clock starts anew */
    {
        pace_start(); if (in_full) { int i; for (i = 0; i < 128; i++) down[i] = 0; joybits = 0; keys_new = 1; }     /* keys let go meanwhile */
        return 1;
    }
    if (t - sec_t >= 200) { speed = (int)(sec_n * 400 / (t - sec_t)); sec_t = t; sec_n = 0; }
    share(t - next);
    if (t - next > 40 || !opt_limit || tape_busy) next = t;          /* too slow: do not try to catch up for ever */
    draw = t - next <= 0 || t - shown >= 16;            /* late: 12 pictures a second are enough */
    if (opt_steady && opt_limit) draw = t - shown >= 8;         /* 25 pictures a second; the rest of the time is the 6809's */
    if (tape_busy && t - shown < 50) draw = 0;
    if (draw) shown = t;
    return draw;
}

/* ---- the keyboard: an ST scan code is one or two of the Dragon's keys, as column * 8 + row + 1 ---- */
#define K(row, col) ((col) * 8 + (row) + 1)
#define SH K(6, 7)
#define LT(c) K(2 + (((c) - 64) >> 3), ((c) - 64) & 7)
#define NUM(n) K((n) >> 3, (n) & 7)
#define UP K(5, 3)
#define DN K(5, 4)
#define LF K(5, 5)
#define RT K(5, 6)
#define CLR K(6, 1)
static const u8 kmap[128][2] = {
    {0,0},{K(6,2),0},{NUM(1),0},{NUM(2),0},{NUM(3),0},{NUM(4),0},{NUM(5),0},{NUM(6),0},{NUM(7),0},{NUM(8),0},{NUM(9),0},{NUM(0),0},{K(1,5),0},{K(1,5),SH},{LF,0},{CLR,0},         /* Esc 1-0 - = Backspace Tab */
    {LT('Q'),0},{LT('W'),0},{LT('E'),0},{LT('R'),0},{LT('T'),0},{LT('Y'),0},{LT('U'),0},{LT('I'),0},{LT('O'),0},{LT('P'),0},{LT('@'),0},{CLR,0},{K(6,0),0},{0,0},{LT('A'),0},{LT('S'),0},        /* Q-P [ ] Return Ctrl A S */
    {LT('D'),0},{LT('F'),0},{LT('G'),0},{LT('H'),0},{LT('J'),0},{LT('K'),0},{LT('L'),0},{K(1,3),0},{K(1,2),0},{LT('@'),0},{SH,0},{K(1,2),0},{LT('Z'),0},{LT('X'),0},{LT('C'),0},{LT('V'),0},        /* D-L ; ' ` Shift \ Z X C V */
    {LT('B'),0},{LT('N'),0},{LT('M'),0},{K(1,4),0},{K(1,6),0},{K(1,7),0},{SH,0},{0,0},{0,0},{K(5,7),0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},     /* B N M , . / Shift Alt Space Caps */
    {0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{CLR,0},{UP,0},{0,0},{K(1,5),0},{LF,0},{0,0},{RT,0},{K(1,3),SH},{0,0},                            /* Home up - left right + */
    {DN,0},{0,0},{0,0},{LF,SH},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},                                         /* down Insert Delete */
    {K(1,2),0},{0,0},{0,0},{NUM(8),SH},{NUM(9),SH},{K(1,7),0},{K(1,2),SH},{NUM(7),0},{NUM(8),0},{NUM(9),0},{NUM(4),0},{NUM(5),0},{NUM(6),0},{NUM(1),0},{NUM(2),0},{NUM(3),0},      /* the number pad: 7-9 4-6 1-3 */
    {NUM(0),0},{K(1,6),0},{K(6,0),0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0},{0,0} };
static u8 held[128];                    /* frames that a key goes on being pressed, where releases are not seen */
static void press(int k) { if (k) { k--; keys[k >> 3] |= (u8)(1 << (k & 7)); } }
void keys_update(void)
{
    static const u8 arrow[6] = { 0x48, 0x50, 0x4b, 0x4d, 0x1d, 0x38 };          /* up down left right, and Control or Alternate to fire */
    int i, j = joybits & 0x8f, x, y;
    for (i = 0; i < 8; i++) keys[i] = 0;
    for (i = 1; i < 128; i++) if (down[i] || held[i])
    {
        if (opt_arrows)
        {
            for (x = 0; x < 6 && arrow[x] != i; x++) ;
            if (x < 6) { j |= x < 4 ? 1 << x : 0x80; continue; }
        }
        press(kmap[i][0]); press(kmap[i][1]);
    }
    y = j & 1 ? 0 : j & 2 ? 63 : 32; x = j & 4 ? 0 : j & 8 ? 63 : 32; fire = 0;
    joyx[0] = joyx[1] = joyy[0] = joyy[1] = 32;
    for (i = 0; i < 2; i++) if (opt_joy == 2 || opt_joy == i) { joyx[i] = (u8)x; joyy[i] = (u8)y; if (j & 0x80) fire |= (u8)(1 << i); }
}
static void hold_keys(int scan, int shift)              /* only for systems without the key vector */
{
    int i;
    for (i = 0; i < 128; i++) if (held[i] && !--held[i]) keys_new = 1;
    if (scan > 0 && scan < 128) { held[scan] = 6; keys_new = 1; }
    if (scan) { if (shift & K_LSHIFT) held[0x2a] = 6; if (shift & K_RSHIFT) held[0x36] = 6; }
}
static void hook(int on)
{
    static void **vec; void **v;
    if (on)
    {
        v = Kbdvbase();
        if (!vec && v) { long os = *(long *)0; (void)os; vec = v - 1; kbd_old = 0; }
    }
    if (!vec) return;
    if (on) { kbd_old = *vec; *vec = kbd_hook; return; }
    for (v = vec; *v != (void *)kbd_hook; v = (void **)*v - 1) if (((long *)*v)[-3] != 0x58425241L) return;     /* XBRA: a later one is before us */
    *v = kbd_old;
}
static long hook_on(void)
{
    u8 *os = *(u8 **)0x4f2L; if (!os || *(u16 *)(os + 2) < 0x200) return 0;         /* TOS 2 and later have it */
    hook(1); return 1;
}
static long hook_off(void) { hook(0); return 0; }
static void killed(long sig) { (void)sig; Supexec(hook_off); Pterm(1); }        /* SIGTERM: without the hook, or the next key is fatal */

/* ---- the machine ---- */
extern u16 cpu_type; 
static long cookies(void)
{
    long *p = *(long **)0x5a0L; int v = 0;
    video_kind = 0;
    if (p) for (; p[0]; p += 2)
    {
        if (p[0] == 0x5f435055L) cpu_type = (u16)p[1];  /* _CPU */
        if (p[0] == 0x53707254L) is_sprint = 1;         /* SprT */
        if (p[0] == 0x5f56444fL) v = (int)(p[1] >> 16); /* _VDO */
        if (p[0] == 0x5f534e44L) has_dma = (int)(p[1] >> 1 & 1);        /* _SND */
    }
    video_kind = v;
    if (cpu_type)                                       /* MOVE from SR is privileged there; MOVE from CCR is not */
    {
        op_movesr = 0x42c0;
        if (cpu_type >= 20) flush_cache(); 
    }
    return 0;
}

/* ---- the picture ---- */
/* VDI colour number -> what is in the screen's memory */
static int pixel(int pen)
{
    static const u8 p4[16] = { 0, 15, 1, 2, 4, 6, 3, 5, 7, 8, 9, 10, 12, 14, 11, 13 }, p2[4] = { 0, 3, 1, 2 };
    if (planes == 1) return pen & 1; if (planes == 2) return p2[pen & 3];
    if (planes == 4) return p4[pen & 15]; return pen < 16 ? (pen == 1 ? 255 : p4[pen]) : pen == 255 ? 15 : pen;
}
static u8 border_pen[3];
/* black, green, yellow, blue, red, buff, cyan, magenta, orange */
static const short drgb[9][3] = { {0,0,0}, {60,1000,60}, {1000,1000,270}, {130,80,720}, {720,30,130}, {1000,1000,1000}, {40,840,440}, {1000,110,1000}, {1000,480,60} };
static void palette(int on)
{
    static const u8 mine[7][2] = { {2,4}, {3,1}, {4,3}, {5,6}, {6,2}, {7,7}, {10,8} }; int i;      /* white, black and the greys stay */
    if (planes != 4 || on == pal_set) return;
    for (i = 0; i < 7; i++) vs_color(vdi, mine[i][0], on ? (short *)drgb[mine[i][1]] : sys_rgb[mine[i][0]]);
    pal_set = on;
}
/* the nearest of the system's colours for each of the Dragon's */
static void choose_pens(void)
{
    u8 pen[10]; short rgb[3]; const short *s; int c, i, k, n = npens > 16 ? 16 : npens; long d, best;
    if (planes > 8)
    {
        for (c = 0; c < 10; c++) pen[c] = (u8)c;
    }
    else for (c = 0; c < 9; c++)
    {
        s = drgb[c]; best = 0x7fffffffL; pen[c ? c + 1 : 0] = 0;
        for (i = 0; i < n; i++)
        {
            vq_color(vdi, i, 0, rgb); d = 0;
            for (k = 0; k < 3; k++) { long e = (rgb[k] - s[k]) >> 2; d += e * e * (k == 1 ? 3 : k == 0 ? 2 : 1); }
            if (d < best) { best = d; pen[c ? c + 1 : 0] = (u8)pixel(i); }
        }
    }
    pen[1] = pen[2]; border_pen[0] = pen[0]; border_pen[1] = pen[2]; border_pen[2] = pen[6];
    video_pens(pen, 0);
}
static u8 border_now = 255;
void border_fill(int pen)
{
    int y, x, k, bytes = 16 * vplanes / 4; u8 *p = vbuf;
    if (vplanes > 8)                                    /* 16 or 32 bits a pixel */
    {
        extern u32 vpixel[]; u16 *w = (u16 *)vbuf; u32 *l = (u32 *)vbuf, v = vpixel[pen & 15];
        for (y = 0; y < 200; y++) for (x = 0; x < 320; x++, w++, l++) if (y < 4 || y >= 196 || x < 32 || x >= 288)
        {
            if (vplanes == 16) *w = (u16)v; else *l = v;
        }
        return;
    }
    for (y = 0; y < 200; y++)
    {
        int all = y < 4 || y >= 196;
        for (k = 0; k < vplanes; k++)
        {
            u16 v = pen >> k & 1 ? 0xffff : 0, *w = (u16 *)p + k;
            for (x = 0; x < 20; x++, w += vplanes) if (all || x < 2 || x > 17) *w = v;
        }
        p += vline;
    }
    (void)bytes;
}
static void use_window_buffer(void)
{
    vplanes = planes; vline = 40L * vplanes; vbuf = wide_buf ? wide_buf : shared;
    video_init(); choose_pens(); border_now = 255;
    from.fd_addr = vbuf; from.fd_w = 320; from.fd_h = 200; from.fd_wdwidth = 20; from.fd_stand = 0; from.fd_nplanes = (short)vplanes;
    video_mode(); scr_all();
}
static void use_full_buffer(void) { vplanes = 4; vline = 160; vbuf = shared; video_init(); }

static void inside(GRECT *r) { wind_rect(win, WF_WORKXYWH, r); }
static void limits(const GRECT *r)
{
    int mx = 320 - r->w, my = 200 - r->h;
    if (mx < 0) mx = 0; if (my < 0) my = 0;
    if (scroll_x > mx) scroll_x = mx; if (scroll_y > my) scroll_y = my; if (scroll_x < 0) scroll_x = 0; if (scroll_y < 0) scroll_y = 0;
}
/* shows a part of the picture, in the window's visible rectangles only */
static void blit(const GRECT *area)
{
    GRECT in, r, s; short p[8]; int ox, oy;
    if (!win) return;
    wind_update(BEG_UPDATE);
    inside(&in); ox = in.w > 320 ? (in.w - 320) / 2 : 0; oy = in.h > 200 ? (in.h - 200) / 2 : 0;
    ox += in.x - scroll_x; oy += in.y - scroll_y;
    wind_rect(win, WF_FIRSTXYWH, &r);
    while (r.w && r.h)
    {
        if (rc_intersect(area, &r) && rc_intersect(&desk, &r) && rc_intersect(&in, &r))
        {
            s.x = (short)ox; s.y = (short)oy; s.w = 320; s.h = 200;
            if (rc_intersect(&r, &s))
            {
                p[4] = s.x; p[5] = s.y; p[6] = (short)(s.x + s.w - 1); p[7] = (short)(s.y + s.h - 1);
                p[0] = (short)(p[4] - ox); p[1] = (short)(p[5] - oy); p[2] = (short)(p[6] - ox); p[3] = (short)(p[7] - oy);
                vs_clip(vdi, 1, &r); vro_cpyfm(vdi, 3, p, &from, &screen);
            }
            if (in.w > 320 || in.h > 200)               /* around it: more border */
            {
                GRECT b; int k;
                vsf_interior(vdi, 1); vsf_color(vdi, 1); vswr_mode(vdi, 1); vs_clip(vdi, 1, &r);
                for (k = 0; k < 4; k++)
                {
                    b = in;
                    if (k == 0) b.h = (short)(oy - in.y); else if (k == 1) { b.y = (short)(oy + 200); b.h = (short)(in.y + in.h - b.y); }
                    else { b.y = (short)oy; b.h = 200; if (k == 2) b.w = (short)(ox - in.x); else { b.x = (short)(ox + 320); b.w = (short)(in.x + in.w - b.x); } }
                    if (b.w > 0 && b.h > 0 && rc_intersect(&r, &b)) vr_recfl(vdi, &b);
                }
            }
        }
        wind_rect(win, WF_NEXTXYWH, &r);
    }
    wind_update(END_UPDATE);
}
static void show(void)
{
    GRECT in, a; int all = 0;
    if (vid_new) video_mode();
    if (vborder != border_now) { border_now = vborder; border_fill(border_pen[vborder]); all = 1; }
    if (video_area()) { video_draw(); } else if (!all) return;
    inside(&in);
    if (all) blit(&in);
    else
    {
        a.x = (short)(in.x - scroll_x + (in.w > 320 ? (in.w - 320) / 2 : 0) + 32 + vx0); a.y = (short)(in.y - scroll_y + (in.h > 200 ? (in.h - 200) / 2 : 0) + 4 + vy0);
        a.w = (short)((vx1 - vx0 + 1)); a.h = (short)((vy1 - vy0 + 1)); blit(&a);
    }
}

/* ---- the menu, made by hand: no resource file ---- */
enum { M_ABOUT, M_OPEN, M_SAVE, M_ROM, M_QUIT, M_RESET, M_SLEEP, M_COLD, M_AGAIN, M_REWIND, M_EJECT, M_CART, M_FULL, M_LIMIT, M_STEADY, M_PAUSE, M_SOUND, M_COLOUR, M_EXACT, M_KEMP, M_SINC, M_CURS, M_ARROWS, M_COUNT };
static OBJECT menu[60]; static short item_ob[M_COUNT]; static int mobs;
static int mob(int parent, int type, long spec, int x, int y, int w, int h)
{
    OBJECT *o = &menu[mobs], *p; int n = mobs++;
    o->ob_next = -1; o->ob_head = o->ob_tail = -1; o->ob_type = (unsigned short)type; o->ob_flags = 0; o->ob_state = 0; o->ob_spec = spec; o->ob_x = (short)x; o->ob_y = (short)y; o->ob_width = (short)w; o->ob_height = (short)h;
    if (parent >= 0)
    {
        p = &menu[parent]; o->ob_next = (short)parent;
        if (p->ob_head < 0) p->ob_head = (short)n; else menu[p->ob_tail].ob_next = (short)n;
        p->ob_tail = (short)n;
    }
    return n;
}
static void make_menu(void)
{
    static const char *const titles[] = { " Desk ", " File ", " Machine ", " Options " };
    static const char *const items[4][14] = {
        { "  About GEORGE...     ", "---------------------", "  1", "  2", "  3", "  4", "  5", "  6", 0 },
        { "  Open...            ^O ", "  Save as...         ^S ", "------------------------", "  Dragon's ROM...       ", "------------------------", "  Quit               ^Q ", 0 },
        { "  Reset              ^R ", "  Sleep              F9 ", "  Switch off and on     ", "------------------------", "  Load the tape again   ", "  Rewind the tape       ", "  Eject the tape        ", "------------------------", "  Remove the cartridge  ", 0 },
        { "  Full screen        ^F ", "------------------------", "  Not above 100%        ", "  Steady 50 Hz          ", "  Pause in background   ", "  Sound                 ", "  Dragon's colours      ", "  Exact flags           ", "------------------------", "  Right joystick        ", "  Left joystick         ", "  Both joysticks        ", "  Arrows are a joystick ", 0 } };
    static const signed char ids[4][13] = { { M_ABOUT, -1, -1, -1, -1, -1, -1, -1 }, { M_OPEN, M_SAVE, -1, M_ROM, -1, M_QUIT }, { M_RESET, M_SLEEP, M_COLD, -1, M_AGAIN, M_REWIND, M_EJECT, -1, M_CART }, { M_FULL, -1, M_LIMIT, M_STEADY, M_PAUSE, M_SOUND, M_COLOUR, M_EXACT, -1, M_KEMP, M_SINC, M_CURS, M_ARROWS } };
    short cw, ch, bw, bh; int bar, act, scr, t, i, x, k, box, n, tx[4];
    graf_handle(&cw, &ch, &bw, &bh); cellh = ch;
    mob(-1, G_IBOX, 0, 0, 0, scr_w, scr_h);
    bar = mob(0, G_BOX, 0x1100, 0, 0, scr_w, bh + (scr_h < 300 ? 0 : 1)); act = mob(bar, G_IBOX, 0, 2 * cw, 0, 0, bh + 1);
    for (t = 0, x = 0; t < 4; t++) { k = (int)strlen(titles[t]) * cw; tx[t] = x; mob(act, G_TITLE, (long)titles[t], x, 0, k, bh); x += k; }
    menu[act].ob_width = (short)x;
    scr = mob(0, G_IBOX, 0, 0, bh + 1, scr_w, scr_h - bh - 1);
    for (t = 0; t < 4; t++)
    {
        for (n = 0; items[t][n]; n++) ;
        k = (int)strlen(items[t][0]) * cw; i = 2 * cw + tx[t]; if (i + k > scr_w - 4) i = scr_w - 4 - k;
        box = mob(scr, G_BOX, 0xff1100L, i, 0, k, n * ch);
        for (i = 0; i < n; i++)
        {
            k = mob(box, G_STRING, (long)items[t][i], 0, i * ch, menu[box].ob_width, ch);
            if (items[t][i][0] == '-') menu[k].ob_state = OS_DISABLED;
            if (ids[t][i] >= 0) item_ob[ids[t][i]] = (short)k;
        }
    }
    menu[mobs - 1].ob_flags = OF_LASTOB;
}
static void check(int id, int on) { menu_icheck(menu, item_ob[id], on); }
static void allow(int id, int on) { menu_ienable(menu, item_ob[id], on); }
static u8 asleep, behind;               /* after F9 it stands still until F9, full screen or a reset; after F10 it runs on while other windows are in front */
static void marks(void)
{
    check(M_SLEEP, asleep); check(M_LIMIT, opt_limit); check(M_STEADY, opt_steady); check(M_PAUSE, opt_pause); check(M_SOUND, opt_sound); check(M_COLOUR, opt_colours); check(M_EXACT, opt_true);
    check(M_KEMP, opt_joy == 0); check(M_SINC, opt_joy == 1); check(M_CURS, opt_joy == 2); check(M_ARROWS, opt_arrows);
    allow(M_AGAIN, tape_in); allow(M_REWIND, tape_in); allow(M_CART, have_cart); allow(M_EJECT, tape_in); allow(M_COLOUR, planes == 4); allow(M_STEADY, opt_limit);
}
static void name(void)
{
    static char t[80]; const char *s = asleep ? " (asleep: F9 wakes it)" : opt_pause && !behind && (!on_top || hidden) ? " (paused)" : tape_busy ? " (tape)" : "";
    if (speed && !*s && frame_cut && frame_cut < frame_t) sprintf(t, " GEORGE: %d%%, 6809 %d%% ", speed, (int)(frame_cut * 100 / frame_t));
    else if (speed && !*s) sprintf(t, " GEORGE: %d%% ", speed); else sprintf(t, " GEORGE%s ", s);
    if (win && strcmp(t, title)) { strcpy(title, t); wind_str(win, WF_NAME, title); }
}

/* ---- settings: GEORGE.INF, plain text beside the program ---- */
static void inf_name(char *b) { sprintf(b, "%sGEORGE.INF", home); }
static void load_inf(void)
{
    char b[180]; long n; u8 *p; char *s;
    inf_name(b); p = mload(b, &n); if (!p) return;
    for (s = strtok((char *)p, "\r\n"); s; s = strtok(0, "\r\n"))
    {
        char *v = strchr(s, '='); int k; if (!v) continue; *v++ = 0; k = atoi(v);
        if (!strcmp(s, "rom")) strcpy(rom32, v);
        else if (!strcmp(s, "limit")) opt_limit = (u8)k; else if (!strcmp(s, "steady")) opt_steady = (u8)k; else if (!strcmp(s, "rest")) opt_pause = (u8)k; else if (!strcmp(s, "sound")) opt_sound = (u8)k;
        else if (!strcmp(s, "colours")) opt_colours = (u8)k; else if (!strcmp(s, "joystick")) opt_joy = (u8)k; else if (!strcmp(s, "arrows")) opt_arrows = (u8)k; else if (!strcmp(s, "path")) strcpy(fpath, v);
    }
    Mfree(p);
}
static void save_inf(void)
{
    char b[180]; int h; static char t[900];
    inf_name(b); h = (int)Fcreate(b, 0); if (h < 0) return;
    sprintf(t, "rom=%s\r\nlimit=%d\r\nsteady=%d\r\nrest=%d\r\nsound=%d\r\ncolours=%d\r\njoystick=%d\r\narrows=%d\r\npath=%s\r\n", rom32, opt_limit, opt_steady, opt_pause, opt_sound, opt_colours, opt_joy, opt_arrows, fpath);
    Fwrite(h, (long)strlen(t), t); Fclose(h);
}

/* ---- commands ---- */
static void say(const char *s) { sprintf(msg, "[1][%s][  OK  ]", s); graf_mouse(ARROW, 0); form_alert(1, msg); }
static void busy(int on) { graf_mouse(on ? BUSYBEE : ARROW, 0); }
static int pick(const char *what, char *out)            /* the file selector; fpath keeps the folder */
{
    short ok = 0; char *s; int r;
    if (!fpath[0]) sprintf(fpath, "%s*.*", home);
    sound_off(); r = fsel_exinput(fpath, fname, &ok, what);
    pace_start(); if (!r || !ok || !fname[0]) return 0;
    strcpy(out, fpath); s = strrchr(out, '\\'); if (!s) s = strrchr(out, ':'); if (s) s[1] = 0; else out[0] = 0;
    strcat(out, fname); return 1;
}
static void open_file(const char *path)
{
    int e; busy(1); sound_off(); asleep = 0; e = file_open(path); busy(0);
    if (e) say(file_error(e));
    marks(); name(); pace_start();
}
static int choose_rom(void)
{
    static char f[300];
    if (!pick("Dragon 32 ROM (16K)", f)) return 0;
    if (!rom_file(f)) { say("This is not a Dragon 32's ROM:|it has 16384 bytes."); return 0; }
    strcpy(rom32, f); save_inf(); return 1;
}
/* The key that asked for full screen must be up before the keyboard is ours: the system would not see it let go and
   repeat it for ever, and SpriNT's AES would be woken by that all the time and leave no processor for us. */
static void let_go(void)
{
    long t = now(); int i;
    while (hook_alive && now() - t < 200)
    {
        for (i = 0; i < 128 && !down[i]; i++) ;
        if (i == 128) break;
        evnt_timer(20);
    }
}
static void full(void)
{
    int own, r;
    sound_off(); let_go(); palette(0); kbd_on = 0; own = sprint_full();       /* with a workspace of its own nothing is locked: the others go on */
    if (!own) { wind_update(BEG_UPDATE); graf_mouse(M_OFF, 0); }
    /* SpriNTtoMac: without a workspace there is no shifter to set */
    if (!own && is_sprint && planes > 8 && video_kind != 3) r = -1;
    else
    {
        asleep = behind = 0; use_full_buffer(); r = full_run();
        if (!r) { asleep = leave_full == LEFT_ASLEEP; behind = leave_full == LEFT_BEHIND; if (leave_full == LEFT_END) quit = 1; }
    }
    if (own) sprint_back(); else { graf_mouse(M_ON, 0); wind_update(END_UPDATE); }
    if (r < 0) say("Full screen is in ST low:|it needs a colour monitor.");
    if (opt_colours && on_top) palette(1);
    use_window_buffer(); while (Cconis()) Crawcin();
    kbd_on = (u8)on_top; pace_start(); { GRECT r; inside(&r); show(); blit(&r); } marks(); name();
}
static void command(int id)
{
    static char f[300]; int e;
    if (id >= M_RESET && id < M_FULL && id != M_SLEEP) asleep = 0;
    switch (id)
    {
    case M_ABOUT: sound_off(); say("GEORGE " VERSION ", a Dragon 32|(C) 2026 Francis C Bullen|Free software: GPL 2 or later|The Dragon's ROM is not|part of it"); break;
    case M_OPEN: if (pick("Open a tape or a program", f)) open_file(f); break;
    case M_SAVE:
        if (!pick("Save a snapshot as .DSN", f)) break;
        if (!strchr(fname, '.')) strcat(f, ".DSN");
        e = file_save(f); if (e) say(file_error(e)); break;
    case M_ROM: e = choose_rom(); if (e) { sound_off(); mach_reset(1); } break;
    case M_QUIT: quit = 1; break;
    case M_RESET: mach_reset(0); break;
    case M_COLD: mach_reset(1); break;
    case M_AGAIN: tape_again(); break;
    case M_REWIND: tape_rewind(); break;
    case M_EJECT: tape_close(); break;
    case M_CART: cart_out(); break;
    case M_FULL: full(); break;
    case M_LIMIT: opt_limit ^= 1; break;
    case M_STEADY: opt_steady ^= 1; frame_cut = 0; break;
    case M_PAUSE: opt_pause ^= 1; behind = 0; save_inf(); break;
    case M_SLEEP: sound_off(); asleep ^= 1; break;
    case M_SOUND: sound_off(); opt_sound ^= 1; break;
    case M_COLOUR: opt_colours ^= 1; palette(opt_colours); choose_pens(); vid_new = 1; border_now = 255; scr_all(); break;
    case M_EXACT: opt_true ^= 1; break;
    case M_KEMP: case M_SINC: case M_CURS: opt_joy = (u8)(id - M_KEMP); keys_new = 1; break;
    case M_ARROWS: opt_arrows ^= 1; keys_new = 1; break;
    }
    marks(); name(); pace_start();
}
static void sliders(void)
{
    GRECT r; inside(&r); limits(&r);
    if (r.h < 200) { wind_set(win, WF_VSLSIZE, (int)(r.h * 5L), 0, 0, 0); wind_set(win, WF_VSLIDE, (int)(scroll_y * 1000L / (200 - r.h)), 0, 0, 0); }
    else { wind_set(win, WF_VSLSIZE, 1000, 0, 0, 0); wind_set(win, WF_VSLIDE, 0, 0, 0, 0); }
}
static void top(int on)
{
    if (on == on_top) return;
    on_top = on; on = on && !hidden; kbd_on = (u8)on; joybits = 0; memset(down, 0, 128); memset(held, 0, 128); keys_new = 1; if (opt_colours) palette(on);
    if (!on) sound_off(); else pace_start();
    speed = 0; name();
}
/* SpriNT: is the workspace with the window the one that is shown? If not, it is like a window in the background. */
static void look(void)
{
    short n, own, shown_, first; int h, t = on_top;
    if (!is_sprint || !appl_getinfo(0x5753, &n, &own, &shown_, &first)) return;
    h = own != shown_; if (h == hidden) return;
    hidden = h; on_top = !(t && !h); top(t); on_top = t; name();
    if (!h) { GRECT r; inside(&r); show(); blit(&r); }
}
static void message(short *m)
{
    GRECT r, w; int i;
    if (m[0] >= 20 && m[0] < 40 && m[3] != win) return;
    switch (m[0])
    {
    case MN_SELECTED:
        for (i = 0; i < M_COUNT; i++) if (item_ob[i] == m[4]) { menu_tnormal(menu, m[3], 1); command(i); return; }
        menu_tnormal(menu, m[3], 1); break;
    case WM_REDRAW: r.x = m[4]; r.y = m[5]; r.w = m[6]; r.h = m[7]; blit(&r); break;
    case WM_TOPPED: wind_set(win, WF_TOP, win, 0, 0, 0); if (!on_top) behind = 0; top(1); break;
    case WM_NEWTOP: case WM_ONTOP: if (!on_top) behind = 0; top(1); break;
    case WM_UNTOPPED: case WM_BOTTOMED: if (m[0] == WM_BOTTOMED) wind_set(win, WF_BOTTOM, 0, 0, 0, 0); top(0); break;
    case WM_CLOSED: quit = 1; break;
    case WM_MOVED: case WM_SIZED:
        r.x = m[4]; r.y = m[5]; r.w = m[6]; r.h = m[7]; i = scroll_y;
        wind_calc(WC_WORK, NAME | CLOSER | MOVER | SIZER | FULLER | UPARROW | DNARROW | VSLIDE, &r, &w); w.x = (short)((w.x + 8) & ~15);     /* even words: the blits are much faster */
        if (w.w > 320) w.w = 320; if (w.h > 200) w.h = 200;
        wind_calc(WC_BORDER, NAME | CLOSER | MOVER | SIZER | FULLER | UPARROW | DNARROW | VSLIDE, &w, &r); if (r.y < desk.y) r.y = desk.y;
        wind_set(win, WF_CURRXYWH, r.x, r.y, r.w, r.h); sliders(); if (i != scroll_y) { inside(&r); blit(&r); } break;
    case WM_FULLED:
        wind_rect(win, WF_CURRXYWH, &r); wind_rect(win, WF_FULLXYWH, &w);
        if (r.x == w.x && r.y == w.y && r.w == w.w && r.h == w.h) wind_rect(win, WF_PREVXYWH, &w);
        wind_set(win, WF_CURRXYWH, w.x, w.y, w.w, w.h); sliders(); inside(&r); blit(&r); break;
    case WM_ARROWED: inside(&r); i = m[4] & 7; scroll_y += i == WA_UPPAGE ? -r.h : i == WA_DNPAGE ? r.h : i == WA_UPLINE ? -8 : i == WA_DNLINE ? 8 : 0; sliders(); blit(&r); break;
    case WM_VSLID: inside(&r); scroll_y = (int)(m[4] * (200L - r.h) / 1000); sliders(); blit(&r); break;
    case AP_TERM: quit = 1; break;
    case 0x4711: { char *p = (char *)((long)(u16)m[3] << 16 | (u16)m[4]); if (p && *p) open_file(p); break; }           /* VA_START */
    }
}
static int shortcut(int key, int shift)
{
    int s = key >> 8 & 255; if (!(shift & K_CTRL)) return 0;
    switch (s) { case 0x18: command(M_OPEN); return 1; case 0x1f: command(M_SAVE); return 1; case 0x10: command(M_QUIT); return 1; case 0x13: command(M_RESET); return 1; case 0x21: command(M_FULL); return 1; }
    return 0;
}
static void loop(void)
{
    short m[8], x, y, b, k, key, n; int e, drawn = 0; long ms;
    pace_start();
    while (!quit)
    {
        int run = !asleep && ((on_top && !hidden) || !opt_pause || behind);
        if (run) { ms = opt_limit ? ahead() * 5 : 0; if (ms < 0) ms = 0; } else ms = 300;
        e = evnt_multi(MU_KEYBD | MU_MESAG | (run || hidden ? MU_TIMER : 0), 0, 0, 0, 0, 0, 0, 0, m, ms, &x, &y, &b, &k, &key, &n);
        if (e & MU_MESAG) { message(m); continue; }
        if (e & MU_KEYBD) { if (shortcut(key, k)) { memset(down, 0, 128); keys_new = 1; continue; } if ((key >> 8 & 255) == 0x44) { command(M_FULL); continue; } if ((key >> 8 & 255) == 0x43) { command(M_SLEEP); continue; } }
        if (!run) { if (hidden) look(); continue; }
        if (!hook_alive) hold_keys(e & MU_KEYBD ? key >> 8 & 255 : 0, k);
        if (opt_limit && ahead() > 0) continue;         /* a key or a message came early */
        if (is_sprint && on_top && !hidden)             /* the joystick in a window: up 1, down 2, left 4, right 8, fire 80, as in full screen */
        {
            long j = sprint_joy(); u8 b = j < 0 ? 0 : (u8)j;
            if (b != joybits)
            {
                joybits = b; keys_new = 1;
            }
        }
        if (run_frame() && !hidden) show();
        if (++drawn >= 50) { drawn = 0; name(); }
        if (is_sprint && drawn % 12 == 0) look();
    }
}
int main(int argc, char **argv)
{
    short in[11]; int i, h; GRECT r, w; short a, b, c, d; long most;
    app = appl_init(); if (app < 0) return 1;
    graf_mouse(ARROW, 0);
    h = (int)Dgetdrv(); home[0] = (char)('A' + h); home[1] = ':'; Dgetpath(home + 2, 0); strcat(home, "\\");
    Supexec(cookies);
    for (i = 0; i < 10; i++) in[i] = 1; in[10] = 2;
    vdi = v_opnvwk(in, work); scr_w = work[0] + 1; scr_h = work[1] + 1; npens = work[13];
    { short ext[60]; short one = 1; vdi_call(vdi, 102, 0, 0, 0, &one, 1, ext + 45, 6, ext, 45); planes = ext[4]; }
    if (planes < 1) planes = 1; if (planes > 8 && planes != 32) planes = 16; if (npens > 256 || npens < 2) npens = 256; if (planes < 8 && npens > 1 << planes) npens = 1 << planes;
    for (i = 0; i < 16; i++) vq_color(vdi, i, 0, sys_rgb[i]);
    wind_rect(0, WF_WORKXYWH, &desk); make_menu(); menu_bar(menu, 1); menu_on = 1; busy(1);
    shared = Mxalloc(32000L + 256, 0); if ((long)shared <= 0) shared = Malloc(32000L + 256);        /* the shifter needs ST memory */
    if (shared) shared = (u8 *)(((long)shared + 255) & ~255L);
    if (planes != 4) wide_buf = Malloc(8000L * planes);
    load_inf();
    if (!shared || (planes != 4 && !wide_buf) || !mach_init()) { say("There is not enough memory."); goto out; }
    rom_load(home); { char t[170]; sprintf(t, "%sROMS\\", home); if (!have_rom) rom_load(t); }
    if (rom32[0]) rom_file(rom32);
    if (!have_rom) { busy(0); say("GEORGE needs a Dragon 32's ROM.|Please choose D32.ROM (16K).|It is looked for beside GEORGE."); if (!choose_rom()) goto out; busy(1); }
    most = (long)Malloc(-1L); jit_size = most - 220000L; if (jit_size > 400000L) jit_size = 400000L; if (jit_size < 60000L) jit_size = most - 40000L;
    if (jit_size < 30000L || !(jit_buf = Malloc(jit_size))) { say("There is not enough memory."); goto out; }
    sound_init(); mach_reset(1);
    use_window_buffer(); if (opt_colours) { palette(1); choose_pens(); }
    w.w = 320; w.h = 200; w.x = (short)(((desk.x + (desk.w - 320) / 2) + 8) & ~15); w.y = (short)(desk.y + 24);
    wind_calc(WC_BORDER, NAME | CLOSER | MOVER | SIZER | FULLER | UPARROW | DNARROW | VSLIDE, &w, &r);
    if (r.x < desk.x) { r.x = desk.x; } if (r.w > desk.w) r.w = desk.w; if (r.h > desk.h) { r.h = desk.h; } r.y = (short)(desk.y + (desk.h - r.h) / 2);
    win = wind_create(NAME | CLOSER | MOVER | SIZER | FULLER | UPARROW | DNARROW | VSLIDE, &r); if (win < 0) { win = 0; say("There is no window left."); goto out; }
    name(); wind_open(win, &r); scroll_y = 4; sliders();
    Psignal(15, killed); Supexec(hook_on); kbd_on = 1; marks(); busy(0);
    if (argc > 1) open_file(argv[1]);
    loop();
    save_inf(); Supexec(hook_off); sound_off();
out:
    if (win) { wind_close(win); wind_delete(win); }
    palette(0); if (menu_on) menu_bar(menu, 0); v_clsvwk(vdi); appl_exit();
    (void)a; (void)b; (void)c; (void)d; (void)want_full; (void)idle;
    return 0;
}
