/* GEORGE: the Dragon around the 6809: memory, the two PIAs, the SAM, frames, interrupts, and the 6809's rare instructions
   Copyright (C) 2026 Francis C Bullen. GPL-2.0-or-later: see LICENSE */
#include "george.h"
#include <tos.h>
#include <stdio.h>
#include <string.h>

u8 joyx[2] = { 32, 32 }, joyy[2] = { 32, 32 }, fire, have_rom, have_cart;
u16 sam;
u16 scrq_buf[1700], *scrq = scrq_buf, *scrq_end = scrq_buf;
long frame_t = T_FRAME, frames, frame_cut, frame_len = T_FRAME;
u8 opt_true;                    /* the user wants exact flags */
long over;                      /* cycles the last frame took too many */
static u8 *mem64, *tag64;       /* 0x8000-0xFFFF, then 0-0x7FFF */
static const char *typetext; static u8 ready; static int polls;

static u8 *grab(long n) { u8 *p = Malloc(n + 2); if (p) { p = (u8 *)(((long)p + 1) & ~1L); memset(p, 0, n); } return p; }

/* ---- memory for a C routine ---- */
int zpeek(u32 a) { return *MEM(a); }
void zpoke(u32 a, int v)
{
    u8 *t = TAG(a);
    a &= 0xffff;
    if (*t & (TG_ROM | TG_IO))
    {
        if (*t & TG_IO) io_write(a, v, slice_end - rT);
        return;
    }
    *MEM(a) = (u8)v;
    if (!*t) return;
    if (*t & TG_SCR)
    {
        long o = t - vtag; int i;
        if (vkind == 0)
        {
            *scrq_end++ = (u16)o; *t &= ~TG_SCR;
        }
        else
        {
            int c = (int)(o & (vbpr - 1)), g = (int)(o / (8 * vbpr)); u8 *q = vtag + (long)g * 8 * vbpr + c;
            *scrq_end++ = (u16)(g * vbpr + c);
            for (i = 0; i < 8; i++)
            {
                *q &= ~TG_SCR; q += vbpr;
            }
        }
    }
    if (*t & TG_CODE)
    {
        code_write(a); codehit = 1;
    }
}
u32 get_sp(void) { return ((u32)zr[8] - (u32)spbase) & 0xffff; }
void set_sp(u32 sp) { zr[8] = (long)(MEM((sp - 1) & 0xffff) + 1); spbase = (u8 *)zr[8] - (sp & 0xffff); }
int getcc(void) { return (rF & 15) | cchi; }
void setcc(int v) { cchi = (u8)(v & 0xf0); rF = (u8)(v & 15); }

/* ---- the PIAs. What can be read at FF00-FF23 lies there in memory, always up to date ----
   0A FF00: keyboard rows in, joystick buttons (bits 0, 1), the joystick is above the converter (bit 7)
   0B FF02: keyboard columns out; its interrupt is the frame    1A FF20: converter (bits 2-7), tape in (bit 0)
   1B FF22: the picture's mode (bits 3-7), one bit of sound (bit 1). Control lines: motor, sound on, which joystick */
u8 pia_was;
static u8 snd_last;
u8 tape_busy;                   /* the ROM is reading the tape: frames that this goes on being said */
static void sound(long t)
{
    int v = dac_on ? (pia_d[2] & pia_dir[2]) & 0xfc : 0;
    if (pia_dir[3] & pia_d[3] & 2) v = v > 191 ? 255 : v + 64;
    if (v != snd_last && sndn < 1020)
    {
        sndt[sndn] = (u16)t; sndv[sndn++] = (u8)v;
    }
    snd_last = (u8)v;
}
static void irqs(void)
{
    irqline = (u8)(((pia_c[1] & 0x81) == 0x81 ? 0x10 : 0) | ((pia_c[2] & 0x81) == 0x81 || (pia_c[3] & 0x81) == 0x81 ? 0x40 : 0));
}
u8 keydown;                     /* any key at all */
static int fits(int p, int v) { return pia_c[p] & 4 ? v : pia_dir[p]; }
static void side0(void)                                 /* FF00 and FF02 */
{
    int i, k = 0, col = (pia_d[1] & pia_dir[1]) | (u8)~pia_dir[1], v;
    if (keydown) for (i = 0; i < 8; i++) if (!(col >> i & 1)) k |= keys[i];
    v = (~k & 0x7f) & ~(fire & 3); if (((pia_d[2] & pia_dir[2]) & 0xfc) <= joycmp) v |= 0x80;
    v = (v & ~pia_dir[0]) | (pia_d[0] & pia_dir[0]);
    *MEM(0xff00) = (u8)(fits(0, v)); *MEM(0xff02) = (u8)(fits(1, col));
}
static void side1(void)                                 /* FF20 and FF22 */
{
    *MEM(0xff20) = (u8)(fits(2, (pia_d[2] & pia_dir[2]) | (~pia_dir[2] & 1)));
    *MEM(0xff22) = (u8)(fits(3, (pia_d[3] & pia_dir[3]) | (~pia_dir[3] & 5)));
}
void mach_pias(void)
{
    int i, sel = (pia_c[0] >> 3 & 1) | (pia_c[1] >> 2 & 2);
    for (i = 0, keydown = 0; i < 8; i++) keydown |= keys[i];
    joycmp = (u8)(((sel & 1 ? joyy : joyx)[sel >> 1]) << 2);
    dac_on = (u8)((pia_c[3] & 8) && sel == 0);
    side0(); side1();
    *MEM(0xff01) = (u8)(pia_c[0] | 0x80); *MEM(0xff03) = (u8)(pia_c[1]); *MEM(0xff21) = (u8)(pia_c[2]); *MEM(0xff23) = (u8)(pia_c[3]);
    irqs();
}
int io_read(u32 a, long t)                              /* each port is there 8 times: only the first is an image */
{
    int r = (int)(a & 0x23);
    if (a >= 0xff40) return *MEM(a); a = 0xff00 | r;
    if (!(r & 1) && MEM(0xff00)[r ^ 1] & 4)             /* reading the data answers the interrupt */
    {
        int p = (r >> 4 & 2) | (r >> 1 & 1);
        if (pia_c[p] & 0xc0)
        {
            int v = *MEM(a); pia_c[p] &= 0x3f; MEM(0xff00)[r ^ 1] = (u8)(p ? pia_c[p] : pia_c[p] | 0x80); irqs(); return v;
        }
        if (r == 0x20 && tape_in && tape_moving) return (*MEM(a) & 0xfe) | tape_ear(t);
    }
    return *MEM(a);
}
void io_write(u32 a, int v, long t)
{
    int p; u16 old;
    if (a >= 0xffc0 && a < 0xffe0)                      /* the SAM: an address for each bit and value */
    {
        old = sam; p = (int)(a >> 1 & 15);
        if (a & 1) sam |= 1 << p; else sam &= ~(1 << p);
        if ((old ^ sam) & 0x3ff) vid_new = 1;
        return;
    }
    if (a >= 0xff40) return;
    p = (int)((a >> 4 & 2) | (a >> 1 & 1));
    if (a & 1)
    {
        old = pia_c[p]; pia_c[p] = (u8)((pia_c[p] & 0xc0) | (v & 0x3f));
        if (p == 2) tape_moving = (u8)(v >> 3 & 1);
        if (p < 2 && !((old ^ v) & 4))                  /* another joystick, or the frame's interrupt: often */
        {
            int sel = (pia_c[0] >> 3 & 1) | (pia_c[1] >> 2 & 2); u8 *m = MEM(0xff00);
            m[p * 2 + 1] = p ? pia_c[1] : pia_c[0] | 0x80;
            joycmp = (u8)((sel & 1 ? joyy[sel >> 1] : joyx[sel >> 1]) << 2); dac_on = (u8)((pia_c[3] & 8) && sel == 0);
            if (pia_c[0] & 4 && !pia_dir[0]) { if (((pia_d[2] & pia_dir[2]) & 0xfc) <= joycmp) m[0] |= 0x80; else m[0] &= 0x7f; } else side0();
            irqs(); sound(t); if (irqline & ~cchi) codehit = 1;
            return;
        }
    }
    else if (pia_c[p] & 4) pia_d[p] = (u8)v; else pia_dir[p] = (u8)v;
    if (p == 3 && (((pia_d[3] & pia_dir[3]) ^ pia_was) & 0xf8))
    {
        pia_was = pia_d[3] & pia_dir[3]; vid_new = 1;
    }
    if (a & 1) mach_pias(); else if (p == 3) side1(); else { side0(); if (p == 2) side1(); }
    if (p > 1 || a & 1) sound(t);
    if (irqline & ~cchi) codehit = 1;                   /* the block ends, so that the interrupt comes in */
}

/* ---- interrupts ---- */
static void push8(int v) { u32 s = (get_sp() - 1) & 0xffff; zpoke(s, v); set_sp(s); }
static void push16(u32 v) { push8((int)(v & 255)); push8((int)(v >> 8)); }
static int pop8(void) { u32 s = get_sp(); int v = zpeek(s); set_sp((s + 1) & 0xffff); return v; }
static u32 pop16(void) { int h = pop8(); return (u32)(h << 8 | pop8()); }
static void push_all(u32 pc)
{
    cchi |= 0x80;
    push16(pc); push16(rU); push16(rY); push16(rX); push8(zdp); push8(rB); push8(rA); push8(getcc());
}
static u32 vector(u32 a) { return (u32)(zpeek(a) << 8 | zpeek(a + 1)); }
/* an interrupt that is allowed is waiting; pc: where the program is. Returns where it goes on */
u32 take_int(u32 pc)
{
    if (irqline & 0x40 && !(cchi & 0x40))
    {
        if (waiting == 2) rT -= 7; else { cchi &= 0x7f; push16(pc); push8(getcc()); rT -= 10; }
        cchi |= 0x50; pc = vector(0xfff6);
    }
    else
    {
        if (waiting == 2) rT -= 7; else { push_all(pc); rT -= 19; }
        cchi |= 0x10; pc = vector(0xfff8);
    }
    waiting = 0; codehit = 0; return pc;
}

/* ---- instructions that are not worth compiling ----
   op: with 100 after 10 and 200 after 11; m: its operand byte; next: the address after it; acc: cycles of the block so far.
   Returns 0 to go on with the block, or 1 to go to zpc. */
static int getreg(int r, u32 next)
{
    switch (r)
    {
    case 0: return rA << 8 | rB; case 1: return rX; case 2: return rY; case 3: return rU; case 4: return (int)get_sp(); case 5: return (int)next;
    case 8: return 0xff00 | rA; case 9: return 0xff00 | rB; case 10: return getcc(); case 11: return 0xff00 | zdp;
    }
    return 0xffff;
}
static void setreg(int r, int v)
{
    switch (r)
    {
    case 0: rA = (u8)(v >> 8); rB = (u8)v; break; case 1: rX = (u16)v; break; case 2: rY = (u16)v; break; case 3: rU = (u16)v; break;
    case 4: set_sp((u32)v & 0xffff); break; case 5: zpc = (u16)v; break; case 8: rA = (u8)v; break; case 9: rB = (u8)v; break; case 10: setcc(v); break; case 11: set_dp(v & 255); break;
    }
}
static void store_u(int v) { rU--; zpoke(rU, v); }
long c_op(long op, long m, long next, long acc)
{
    int v, r, k; u32 s;
    codehit = 0; zpc = (u16)next;
    switch ((int)op)
    {
    case 0x19:                                          /* DAA */
        v = rA; r = 0;
        if ((cchi & 0x20) || (v & 15) > 9) r = 6;
        if ((rF & 1) || v > 0x99 || ((v & 15) > 9 && v >= 0x90)) r |= 0x60;
        k = v + r; rA = (u8)k; rF = (u8)((rF & 2) | ((k & 255) ? 0 : 4) | (k >> 4 & 8) | (rF & 1) | (k >> 8 & 1)); return 0;
    case 0x1f: k = getreg((int)(m >> 4), next); setreg((int)(m & 15), (m >> 4) == 10 ? k | 0xff00 : k); break;
    case 0x1e:
        r = getreg((int)(m >> 4), next); k = getreg((int)(m & 15), next);
        setreg((int)(m & 15), r); setreg((int)(m >> 4), k);
        if ((m >> 4) == 4 || (m & 15) == 4) { if ((m >> 4) < 5 || (m >> 4) == 8 || (m >> 4) == 9) if ((m & 15) < 5 || (m & 15) == 8 || (m & 15) == 9) return 0; }
        break;
    case 0x34:
        if (m & 128) push16((u32)next); if (m & 64) push16(rU); if (m & 32) push16(rY); if (m & 16) push16(rX);
        if (m & 8) push8(zdp); if (m & 4) push8(rB); if (m & 2) push8(rA); if (m & 1) push8(getcc());
        if (!codehit) return 0; break;
    case 0x36:
        if (m & 128) { store_u((int)(next & 255)); store_u((int)(next >> 8)); }
        if (m & 64) { s = get_sp(); store_u((int)(s & 255)); store_u((int)(s >> 8)); }
        if (m & 32) { store_u(rY & 255); store_u(rY >> 8); }
        if (m & 16) { store_u(rX & 255); store_u(rX >> 8); }
        if (m & 8) store_u(zdp); if (m & 4) store_u(rB); if (m & 2) store_u(rA); if (m & 1) store_u(getcc());
        if (!codehit) return 0; break;
    case 0x35:
        if (m & 1) setcc(pop8()); if (m & 2) rA = (u8)pop8(); if (m & 4) rB = (u8)pop8(); if (m & 8) set_dp(pop8());
        if (m & 16) rX = (u16)pop16(); if (m & 32) rY = (u16)pop16(); if (m & 64) rU = (u16)pop16(); if (m & 128) zpc = (u16)pop16(); break;
    case 0x37:
        if (m & 1) setcc(zpeek(rU++)); if (m & 2) rA = (u8)zpeek(rU++); if (m & 4) rB = (u8)zpeek(rU++); if (m & 8) set_dp(zpeek(rU++));
        if (m & 16) { rX = (u16)vector(rU); rU += 2; } if (m & 32) { rY = (u16)vector(rU); rU += 2; } if (m & 64) { set_sp(vector(rU)); rU += 2; } if (m & 128) { zpc = (u16)vector(rU); rU += 2; } break;
    case 0x3b:                                          /* RTI */
        setcc(pop8());
        if (cchi & 0x80)
        {
            rA = (u8)pop8(); rB = (u8)pop8(); set_dp(pop8()); rX = (u16)pop16(); rY = (u16)pop16(); rU = (u16)pop16(); acc += 9;
        }
        zpc = (u16)pop16(); break;
    case 0x3c: setcc(getcc() & (int)m); push_all((u32)next); waiting = 2; goto wait;
    case 0x13: waiting = 1;
    wait:
        rT -= (short)acc; codehit = 0;
        if (waiting == 1 && irqline) waiting = 0;
        else if (waiting == 2 && irqline & ~cchi) ;
        else if (waiting == 1 && pia_c[0] & 1) { long t = slice_end - rT; waiting = 0; rT -= (short)(T_LINE - t % T_LINE); }       /* it waits for the next line */
        else if (rT >= 0) rT = -1;                      /* for the next frame */
        return 1;
    case 0x3f: push_all((u32)next); cchi |= 0x50; zpc = (u16)vector(0xfffa); break;
    case 0x13f: push_all((u32)next); zpc = (u16)vector(0xfff4); break;
    case 0x23f: push_all((u32)next); zpc = (u16)vector(0xfff2); break;
    }
    codehit = 0; rT -= (short)acc; return 1;
}

/* ---- the machine ---- */
int mach_init(void)
{
    int i;
    mem64 = grab(65536L + 768); tag64 = grab(65536L + 768); hitmap = grab(8192); volmap = grab(8192);
    if (!mem64 || !tag64 || !hitmap || !volmap) return 0;
    for (nctx = 0; nctx < NCTX; nctx++) if ((nctx && (long)Malloc(-1L) < 150000L) || !(ctx_tab[nctx] = grab(32768L))) break;
    if (!nctx) return 0;
    mbase = mem64 + 256 + 32768L; tbase = tag64 + 256 + 32768L;     /* n,X may reach over the seam at 0x8000: writes there take the slow way, which gets it right */
    memset(tag64, TG_ROM, 256); memset(tbase + 32768L, TG_ROM, 256);
    memset(MEM(0x8000), 0xff, 32768L); memset(TAG(0x8000), TG_ROM, 32768L);
    for (i = 0xff00; i < 0xffe0; i++) *TAG(i) = TG_IO;
    vmem = MEM(0); vtag = TAG(0);
    return 1;
}
int rom_file(const char *path)                          /* 16K, or with the 16 bytes that other emulators put before it */
{
    long z; u8 *p = mload(path, &z), *q = p; int ok = 0;
    if (!p) return 0;
    if (z == 16400L) q += 16;
    if (z == 16384L || z == 16400L)
    {
        memcpy(MEM(0x8000), q, 16384); memcpy(MEM(0xfff0), q + 0x3ff0, 16); memcpy(mbase + 32768L, q, 256); have_rom = ok = 1;     /* after 0x7FFF: the ROM once more */
    }
    Mfree(p); return ok;
}
int rom_load(const char *dir)
{
    static const char *const n[] = { "D32.ROM", "DRAGON32.ROM", "DRAGON.ROM", 0 }; char b[200]; int i;
    for (i = 0; n[i]; i++)
    {
        sprintf(b, "%s%s", dir, n[i]); if (rom_file(b)) return 1;
    }
    return 0;
}
void scr_all(void)
{
    int i, n = vkind == 0 ? 512 : vrows * vbpr, z = vkind == 0 ? 512 : vrows * 8 * vbpr; u16 *q = scrq;
    for (i = 0; i < z; i++) vtag[i] &= ~TG_SCR;
    for (i = 0; i < n; i++) *q++ = (u16)i;
    scrq_end = q;
}
void mach_reset(int cold)
{
    int i;
    for (i = 0; i < 4; i++) pia_d[i] = pia_dir[i] = pia_c[i] = 0;
    sam = 0; pia_was = 0; dac_on = 0; snd_last = 0; sndn = 0; tape_moving = 0; waiting = 0; codehit = 0;
    if (cold)
    {
        memset(MEM(0), 0, 32768L); set_sp(0x7fff);
    }
    for (i = 0; i < 7; i++) zr[i] = 0;
    typetext = 0; type_trap = 0; ready = 0;
    jit_forget(); set_dp(0); setcc(0x50); zpc = (u16)vector(0xfffe); over = 0; rT = 0; zexit = 0;
    mach_pias(); vid_new = 1;
}

/* ---- running ---- */
void type_text(const char *s) { typetext = s; polls = 0; if (!type_trap) { type_trap = 1; jit_flush(); } }
static void set_exact(int on)
{
    if (on == opt_exact) return;
    opt_exact = (u8)on; opt_stack = on ? 2 : 0; jit_flush();
}
/* one of the ROM's routines that are done here */
static void trap(void)
{
    int v;
    if (zpc == ROM_KEY)
    {
        if (vector(get_sp()) != 0xb540)                 /* only BASIC's own line is typed; others look for BREAK: on with PSHS B,X */
        {
            push16(rX); push8(rB); rT -= 8; zpc = ROM_KEY + 2; codehit = 0;
            if (!tape_moving && typetext && ++polls > 300) { type_trap = 0; typetext = 0; jit_flush(); }        /* a program has started by itself */
            return;
        }
        ready = 1; polls = 0;
        if (typetext && *typetext)
        {
            v = *typetext++; rA = (u8)v; rF = 0; zpc = (u16)pop16(); rT -= 40; return;
        }
        type_trap = 0; typetext = 0; jit_flush(); return;
    }
    tape_busy = 15;
    if (zpc == ROM_BIT) { v = tape_bit(); if (v < 0) goto end; rF = (u8)((rF & 14) | v); rT -= 60; }
    else if (zpc == ROM_BYTE) { v = tape_byte(); if (v < 0) goto end; rA = (u8)v; zpoke((u32)zdp << 8 | 0x83, 0); rF = (u8)((rF & 1) | 4); rT -= 300;     /* a Dragon needs 5000 or so */ }
    else
    {
        cchi |= 0x50; io_write(0xff21, pia_c[2] | 8, slice_end - rT); tape_leader(); rA = 0; zpoke((u32)zdp << 8 | 0x84, 0); rF = 4; rT -= 2000;
    }
    codehit = 0; zpc = (u16)pop16(); return;
end:                                                    /* the tape has run out: the real routine waits, as a Dragon does */
    tape_trap = 0; jit_flush();
}
void mach_frame(void)
{
    static u8 k[8]; static u8 j[5]; int i, ch = 0;
    set_exact(opt_true || opt_step);
    frame_len = frame_cut && !tape_busy ? frame_cut : frame_t;
    if (sam & 0x1000) frame_len = frame_len * 2; else if (sam & 0x800) frame_len += frame_len >> 2;     /* the fast rates */
    for (i = 0; i < 8; i++) if (k[i] != keys[i]) { k[i] = keys[i]; ch = 1; }
    for (i = 0; i < 5; i++) { u8 v = i < 2 ? joyx[i] : i < 4 ? joyy[i - 2] : fire; if (j[i] != v) { j[i] = v; ch = 1; } }
    slice_end = frame_len; rT = (short)(frame_len - over); sndn = 0;
    pia_c[1] |= 0x80; if (have_cart) pia_c[3] |= 0x80;  /* the frame's interrupt; a cartridge asks to be started */
    MEM(0xff00)[3] = pia_c[1]; MEM(0xff00)[0x23] = pia_c[3]; irqs();
    if (ch) mach_pias();
    if (waiting)
    {
        if (waiting == 1 && irqline) waiting = 0;
        if (waiting == 2 && irqline & ~cchi) zpc = (u16)take_int(zpc);
    }
    if (waiting) rT = -1;
    else while (rT >= 0)
    {
        run_cpu();
        if (zexit == X_TRAP) { zexit = X_TIME; trap(); }
        else break;
    }
    if (tape_busy) tape_busy--;
    over = -rT;
    tape_frame(frame_len);
    frames++;
}
void boot(void)
{
    int i;
    ready = 0; typetext = 0; type_trap = 1; jit_flush();
    for (i = 0; i < 400 && !ready; i++) mach_frame();
}
