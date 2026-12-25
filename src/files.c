/* GEORGE: tapes, snapshots, cartridges and programs from and to files
   Copyright (C) 2026 Francis C Bullen. GPL-2.0-or-later: see LICENSE */
#include "george.h"
#include <tos.h>
#include <string.h>

/* a whole file; Mfree it */
u8 *mload(const char *path, long *n)
{
    int h = (int)Fopen(path, 0); long z, r; u8 *p;
    *n = 0; if (h < 0) return 0;
    z = Fseek(0, h, 2); Fseek(0, h, 0);
    if (z <= 0 || !(p = Malloc(z + 4))) { Fclose(h); return 0; }
    r = Fread(h, z, p); Fclose(h);
    if (r != z) { Mfree(p); return 0; }
    p[z] = p[z + 1] = 0; *n = z; return p;
}
const char *file_error(int n)
{
    static const char *const t[] = { "", "The file cannot be read.", "This kind of file is not known.", "The file is damaged.",
        "This kind of .PAK is packed.|Save it unpacked with the|program that made it.", "The Dragon's ROM is missing.", "The file cannot be written." };
    return t[n];
}
#define BE(p) ((u32)((p)[0] << 8 | (p)[1]))
#define LE(p) ((u32)((p)[0] | (p)[1] << 8))
extern u8 pia_was; extern long over;
static void eject(void) { memset(MEM(0xc000), 0xff, 0x3f00); have_cart = 0; }
static void load(u32 a, const u8 *p, long n)            /* into the RAM */
{
    if (a >= 0x8000) return; if ((long)a + n > 0x8000) n = 0x8000 - (long)a;
    if (n > 0) memcpy(MEM(a), p, n);
}
static void ready(void) { jit_forget(); pia_was = pia_d[3] & pia_dir[3]; mach_pias(); vid_new = 1; over = 0; rT = 0; zexit = 0; codehit = 0; }

/* the first name on a tape says what follows it: 0 BASIC, 2 machine code */
static int kind(const u8 *p, long n)
{
    long i; if (n > 4096) n = 4096;
    for (i = 0; i + 13 < n; i++) if (p[i] == 0x55 && p[i + 1] == 0x3c && p[i + 2] == 0 && p[i + 3] >= 0x0f) return p[i + 12];
    return 0;
}
static void start_tape(const u8 *p, long n) { mach_reset(1); tape_rewind(); type_text(kind(p, n) == 2 ? "CLOADM\rEXEC\r" : "CLOAD\rRUN\r"); }
static u8 tkind;
void tape_again(void) { mach_reset(1); tape_rewind(); type_text(tkind == 2 ? "CLOADM\rEXEC\r" : "CLOAD\rRUN\r"); }

static int cart(const u8 *p, long n)
{
    if (n > 16 && p[0] == 'D' && p[1] == 'G' && p[2] == 'N') { p += 16; n -= 16; }
    if (n < 256) return 3; if (n > 0x3f00) n = 0x3f00;
    eject(); memcpy(MEM(0xc000), p, n); have_cart = 1; mach_reset(1); return 0;
}
/* machine code with an address: BASIC has to be running first */
static void program(u32 a, const u8 *p, long n) { eject(); mach_reset(1); boot(); load(a, p, n); }
static void go(u32 pc) { zpc = (u16)pc; ready(); }

/* .PAK: length and address (low byte first), the bytes, and perhaps a name of 33 bytes and registers. The full kind, of all the
   memory, comes from PC-Dragon and the CoCo emulators for the PC; what is where in it was worked out from such files. */
static int pak(const u8 *p, long n)
{
    long z = (long)LE(p); u32 a = LE(p + 2); const u8 *q = p + 4 + z, *r;
    if (n < 5) return 3;
    if (a >= 0xc000) return cart(p + 4, n - 4 < z ? n - 4 : z);
    if (z >= 0x8000)
    {
        static const u8 smode[8] = { 1, 1, 2, 3, 4, 5, 6, 6 }; int v; u32 base;
        if (n < 4 + z + 90) return 4;
        mach_reset(1); load(a, p + 4, z);
        if (z > 0xc100 && zpeek(0xc000) == 0xff && (p[4 + 0xc000] != 0xff || p[4 + 0xc001] != 0xff)) memcpy(MEM(0xc000), p + 4 + 0xc000, 0x3f00);
        r = q + 33; rX = (u16)LE(r + 2); rY = (u16)LE(r + 4); rU = (u16)LE(r + 6); set_sp(LE(r + 8));
        set_dp(r[11]); rB = r[12]; rA = r[13]; v = q[53];                               /* the PC's flags: S 80, Z 40, C 1; O in the next byte */
        setcc((q[55] & 0xf0) | (v >> 4 & 8) | (v >> 4 & 4) | (v & 1) | (q[54] >> 2 & 2)); zpc = (u16)LE(r);
        pia_dir[0] = 0; pia_c[0] = q[81] | 4; pia_dir[1] = 0xff; pia_d[1] = q[82]; pia_c[1] = q[59] | 4;
        pia_dir[2] = 0xfe; pia_d[2] = q[84]; pia_c[2] = q[85] | 4; pia_dir[3] = 0xf8; pia_d[3] = q[60]; pia_c[3] = q[87] | 4;
        base = LE(q + 61); sam = (u16)((base >> 9 & 127) << 3 | (q[60] & 0x80 ? smode[q[60] >> 4 & 7] : 0));
        ready(); return 0;
    }
    if (a >= 0x8000) return 3;
    {
        u32 at = n >= (long)LE(p) + 39 ? LE(q + 33) : n > 39 && n < 4 + z ? LE(p + n - 2) : a;
        if (n < 4 + z) { z = n - 39; if (at >= a + z) return 3; }       /* cut short: hopeless if its start is missing */
        program(a, p + 4, z); go(at);
    }
    return 0;
}
/* .DSN, of DREaM on the Amiga: pieces with a name of 4 letters and a length */
static int dsn(const u8 *p, long n)
{
    const u8 *q = p + 28, *e = p + n, *reg = 0, *io = 0, *hw = 0, *m = 0; long z, mz = 0;
    while (q + 8 <= e)
    {
        z = (long)(BE(q + 4) << 16 | BE(q + 6)); if (z < 0 || q + 8 + z > e) z = e - q - 8;
        if (!memcmp(q, "PIAR", 4)) io = q + 8; else if (!memcmp(q, "PREG", 4)) reg = q + 8; else if (!memcmp(q, "DHW ", 4)) hw = q + 8; else if (!memcmp(q, "MEMD", 4)) { m = q + 8; mz = z; }
        q += 8 + z;
    }
    if (!m) return 3;
    if (!reg) return cart(m, mz);
    mach_reset(1); load(0, m, mz);
    rA = reg[0]; rB = reg[1]; rX = (u16)BE(reg + 2); rY = (u16)BE(reg + 4); set_sp(BE(reg + 6)); rU = (u16)BE(reg + 8); zpc = (u16)BE(reg + 10); set_dp(reg[12]); setcc(reg[13]);
    if (io) { int i; for (i = 0; i < 4; i++) { pia_d[i] = io[i * 3]; pia_dir[i] = io[i * 3 + 1]; pia_c[i] = io[i * 3 + 2]; } }
    if (hw) sam = (u16)((hw[0] & 7) | (hw[1] & 127) << 3);
    ready(); return 0;
}
static int bin(const u8 *p, long n)                     /* DragonDOS: 55 02 address length start AA. CoCo: 00 length address ..., FF 0 0 start */
{
    const u8 *e = p + n; int first = 1;
    if (p[0] == 0x55 && n > 9 && p[8] == 0xaa)
    {
        program(BE(p + 2), p + 9, (long)BE(p + 4) < n - 9 ? (long)BE(p + 4) : n - 9); go(BE(p + 6)); return 0;
    }
    while (p + 5 <= e)
    {
        long z = (long)BE(p + 1);
        if (p[0] == 0xff) { if (first) return 3; go(BE(p + 3)); return 0; }
        if (p[0] || p + 5 + z > e) return 3;
        if (first) { eject(); mach_reset(1); boot(); first = 0; }
        load(BE(p + 3), p + 5, z); p += 5 + z;
    }
    return 3;
}
static int ext(const char *path, const char *x)
{
    int n = (int)strlen(path), i;
    if (n < 4 || path[n - 4] != '.') return 0;
    for (i = 0; i < 3; i++) { int c = path[n - 3 + i]; if (c >= 'a' && c <= 'z') c -= 32; if (c != x[i]) return 0; }
    return 1;
}
int file_open(const char *path)
{
    long n; int e = 2; u8 *p = mload(path, &n);
    if (!p) return 1;
    if (ext(path, "CAS")) { if (n < 16) { Mfree(p); return 3; } eject(); tkind = (u8)kind(p, n); tape_open(p, n); start_tape(p, n); return 0; }
    if (tape_in) tape_close();
    if (n > 40 && !memcmp(p, "$VER:Dragon", 11)) e = dsn(p, n);
    else if (ext(path, "PAK")) e = pak(p, n);
    else if (ext(path, "ROM") || ext(path, "CCC") || ext(path, "DGN")) e = cart(p, n);
    else if (ext(path, "BIN") || ext(path, "DWN")) e = bin(p, n);
    Mfree(p); return e;
}
void cart_out(void) { eject(); mach_reset(1); }
static void put(u8 *p, u32 v) { p[0] = (u8)(v >> 8); p[1] = (u8)v; }
static int piece(int f, const char *name, const void *d, long n)
{
    u8 h[8]; memcpy(h, name, 4); put(h + 4, (u32)n >> 16); put(h + 6, (u32)n & 0xffff);
    return Fwrite(f, 8, h) != 8 || Fwrite(f, n, d) != n;
}
int file_save(const char *path)                         /* .DSN */
{
    static const char ver[28] = "$VER:Dragon/Tandy-Snapshot "; u8 b[18]; int f = (int)Fcreate(path, 0), bad, i;
    if (f < 0) return 6;
    bad = Fwrite(f, 28, ver) != 28;
    memset(b, 0, 18); b[0] = 1; bad |= piece(f, "HDR ", b, 4); b[0] = 0;
    for (i = 0; i < 4; i++) { b[i * 3] = pia_d[i]; b[i * 3 + 1] = pia_dir[i]; b[i * 3 + 2] = pia_c[i]; }
    bad |= piece(f, "PIAR", b, 18); memset(b, 0, 18);
    b[0] = rA; b[1] = rB; put(b + 2, rX); put(b + 4, rY); put(b + 6, get_sp()); put(b + 8, rU); put(b + 10, zpc); b[12] = zdp; b[13] = (u8)getcc();
    bad |= piece(f, "PREG", b, 14); memset(b, 0, 18); b[0] = sam & 7; b[1] = (u8)(sam >> 3 & 127);
    bad |= piece(f, "DHW ", b, 4); b[0] = b[1] = 0; bad |= piece(f, "MHW ", b, 4); bad |= piece(f, "MEMD", MEM(0), 32768L);
    Fclose(f); return bad ? 6 : 0;
}
