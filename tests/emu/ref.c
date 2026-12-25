/* A plain 6809 interpreter to compare with: written from the data sheet's tables, not from the compiler.
   Copyright (C) 2026 Francis C Bullen. GPL-2.0-or-later */
#include "ref.h"
M6809 z; int irq;
#define C 1
#define V 2
#define Z 4
#define N 8
#define I 16
#define H 32
#define F 64
#define E 128
static int f8(void) { return rdb(z.pc++); }
static int f16(void) { int h = f8(); return h << 8 | f8(); }
static int r16(int a) { int h = rdb(a & 0xffff); return h << 8 | rdb((a + 1) & 0xffff); }
static void w16(int a, int v) { wrb(a & 0xffff, v >> 8 & 255); wrb((a + 1) & 0xffff, v & 255); }
static void pS(int v) { wrb(--z.s, v & 255); } static void pS16(int v) { pS(v); pS(v >> 8); }
static int gS(void) { return rdb(z.s++); } static int gS16(void) { int h = gS(); return h << 8 | gS(); }
static int D(void) { return z.a << 8 | z.b; } static void sD(int v) { z.a = v >> 8; z.b = v; }
static void fl(int mask, int v) { z.cc = (z.cc & ~mask) | (v & mask); }
static int nz8(int v) { v &= 255; return (v ? 0 : Z) | (v & 128 ? N : 0); }
static int nz16(int v) { v &= 0xffff; return (v ? 0 : Z) | (v & 0x8000 ? N : 0); }
static int add8(int a, int b, int c) { int r = a + b + c; fl(H | N | Z | V | C, nz8(r) | (r > 255 ? C : 0) | ((a & 15) + (b & 15) + c > 15 ? H : 0) | (~(a ^ b) & (a ^ r) & 128 ? V : 0)); return r & 255; }
static int sub8(int a, int b, int c) { int r = a - b - c; fl(N | Z | V | C, nz8(r) | (r < 0 ? C : 0) | ((a ^ b) & (a ^ r) & 128 ? V : 0)); return r & 255; }
static int add16(int a, int b) { int r = a + b; fl(N | Z | V | C, nz16(r) | (r > 65535 ? C : 0) | (~(a ^ b) & (a ^ r) & 0x8000 ? V : 0)); return r & 0xffff; }
static int sub16(int a, int b) { int r = a - b; fl(N | Z | V | C, nz16(r) | (r < 0 ? C : 0) | ((a ^ b) & (a ^ r) & 0x8000 ? V : 0)); return r & 0xffff; }
static int ld8(int v) { fl(N | Z | V, nz8(v)); return v; }
static int ld16(int v) { fl(N | Z | V, nz16(v)); return v; }
static uint16_t *xr(int p) { switch (p >> 5 & 3) { case 0: return &z.x; case 1: return &z.y; case 2: return &z.u; } return &z.s; }
static int idx(void) {
    int p = f8(), a = 0; uint16_t *r = xr(p);
    if (!(p & 128)) { z.t += 1; return (*r + ((p & 31) > 15 ? (p & 31) - 32 : (p & 31))) & 0xffff; }
    switch (p & 15) {
    case 0: a = *r; *r += 1; z.t += 2; break; case 1: a = *r; *r += 2; z.t += 3; break;
    case 2: *r -= 1; a = *r; z.t += 2; break; case 3: *r -= 2; a = *r; z.t += 3; break;
    case 4: a = *r; break; case 5: a = *r + (int8_t)z.b; z.t += 1; break; case 6: a = *r + (int8_t)z.a; z.t += 1; break;
    case 8: a = (int8_t)f8(); a += *r; z.t += 1; break; case 9: a = f16(); a += *r; z.t += 4; break; case 11: a = *r + D(); z.t += 4; break;
    case 12: a = (int8_t)f8(); a += z.pc; z.t += 1; break; case 13: a = f16(); a += z.pc; z.t += 5; break; case 15: a = f16(); z.t += 2; break;
    }
    a &= 0xffff; if (p & 16) { a = r16(a); z.t += 3; } return a;
}
/* the address for mode 1 direct, 2 indexed, 3 extended; the cycles above those of the immediate form */
static int ea(int m) { if (m == 1) return z.dp << 8 | f8(); if (m == 2) return idx(); return f16(); }
static int rmw(int op, int v) {
    int r, c = z.cc & C;
    switch (op) {
    case 0: r = -v & 255; fl(N | Z | V | C, nz8(r) | (v ? C : 0) | (v == 128 ? V : 0)); return r;
    case 3: r = ~v & 255; fl(N | Z | V | C, nz8(r) | C); return r;
    case 4: r = v >> 1; fl(N | Z | C, nz8(r) | (v & 1)); return r;
    case 6: r = v >> 1 | c << 7; fl(N | Z | C, nz8(r) | (v & 1)); return r;
    case 7: r = v >> 1 | (v & 128); fl(N | Z | C, nz8(r) | (v & 1)); return r;
    case 8: r = v << 1 & 255; fl(N | Z | V | C, nz8(r) | v >> 7 | ((v ^ v << 1) & 128 ? V : 0)); return r;
    case 9: r = (v << 1 | c) & 255; fl(N | Z | V | C, nz8(r) | v >> 7 | ((v ^ v << 1) & 128 ? V : 0)); return r;
    case 10: r = (v - 1) & 255; fl(N | Z | V, nz8(r) | (v == 128 ? V : 0)); return r;
    case 12: r = (v + 1) & 255; fl(N | Z | V, nz8(r) | (v == 127 ? V : 0)); return r;
    case 13: fl(N | Z | V, nz8(v)); return v;
    case 15: fl(N | Z | V | C, Z); return 0;
    }
    return v;
}
static int cond(int k) {
    int c = z.cc & 1, v = z.cc >> 1 & 1, e = z.cc >> 2 & 1, n = z.cc >> 3 & 1, r = 1;
    switch (k >> 1) { case 0: r = 1; break; case 1: r = !(c | e); break; case 2: r = !c; break; case 3: r = !e; break; case 4: r = !v; break; case 5: r = !n; break; case 6: r = n == v; break; case 7: r = !e && n == v; break; }
    return k & 1 ? !r : r;
}
static int gr(int r) { switch (r) { case 0: return D(); case 1: return z.x; case 2: return z.y; case 3: return z.u; case 4: return z.s; case 5: return z.pc; case 8: return 0xff00 | z.a; case 9: return 0xff00 | z.b; case 10: return 0xff00 | z.cc; case 11: return 0xff00 | z.dp; } return 0xffff; }
static void sr(int r, int v) { switch (r) { case 0: sD(v); break; case 1: z.x = v; break; case 2: z.y = v; break; case 3: z.u = v; break; case 4: z.s = v; break; case 5: z.pc = v; break; case 8: z.a = v; break; case 9: z.b = v; break; case 10: z.cc = v; break; case 11: z.dp = v; } }
static void all(void) { z.cc |= E; pS16(z.pc); pS16(z.u); pS16(z.y); pS16(z.x); pS(z.dp); pS(z.b); pS(z.a); pS(z.cc); }
static int bit(int m) { int n = 0; for (int i = 0; i < 8; i++) if (m >> i & 1) n += i < 4 ? 1 : 2; return n; }
void zstep(void) {
    int o, pg = 0, m, a, v, k;
    if (irq & F && !(z.cc & F)) { if (z.wait == 2) z.t += 7; else { z.cc &= ~E; pS16(z.pc); pS(z.cc); z.t += 10; } z.wait = 0; z.cc |= F | I; z.pc = r16(0xfff6); return; }
    if (irq & I && !(z.cc & I)) { if (z.wait == 2) z.t += 7; else { all(); z.t += 19; } z.wait = 0; z.cc |= I; z.pc = r16(0xfff8); return; }
    o = f8(); if (o == 0x10 || o == 0x11) { pg = o - 0xf; o = f8(); }
    m = o >> 4 & 3; k = o & 15;
    if (pg) {
        if (pg == 1 && o >> 4 == 2 && k) { v = f16(); z.t += 5; if (cond(k)) { z.pc += v; z.t += 1; } return; }
        if (o == 0x3f) { all(); z.pc = r16(pg == 1 ? 0xfff4 : 0xfff2); z.t += 20; return; }
        if (o >= 0x80 && (k == 3 || k == 12 || k == 14 || k == 15)) {
            int hi = o & 0x40; uint16_t *r = pg == 1 ? (hi ? &z.s : &z.y) : k == 3 ? &z.u : &z.s;
            if (!(k == 15 && m == 0) && !(hi && (k == 3 || k == 12)) && !(pg == 2 && k > 12)) {
                if (k == 15) { a = ea(m); z.t += m == 3 ? 7 : 6; ld16(*r); w16(a, *r); return; }
                int bs = k == 14 ? 4 : 5; if (m == 0) { v = f16(); z.t += bs; } else { a = ea(m); v = r16(a); z.t += bs + (m == 3 ? 3 : 2); }
                if (k == 14) *r = ld16(v); else sub16(pg == 1 && k == 3 ? D() : *r, v); return;
            }
        }
        z.t += 2; return;
    }
    if (o < 0x10 || (o >= 0x40 && o < 0x80)) {
        int g = o >> 4;
        if (k == 14 && g != 4 && g != 5) { z.pc = ea(g == 0 ? 1 : g == 6 ? 2 : 3); z.t += g == 7 ? 4 : 3; return; }
        if (k == 1 || k == 2 || k == 5 || k == 11 || k == 14) { z.t += 2; return; }
        if (g == 4) { z.a = rmw(k, z.a); z.t += 2; return; } if (g == 5) { z.b = rmw(k, z.b); z.t += 2; return; }
        a = ea(g == 0 ? 1 : g == 6 ? 2 : 3); z.t += g == 7 ? 7 : 6; v = k == 15 ? 0 : rdb(a); v = rmw(k, v); if (k != 13) wrb(a, v); return;
    }
    if (o >= 0x80) {
        int hi = o & 0x40; uint8_t *r = hi ? &z.b : &z.a;
        if (k == 3 || k == 12 || k == 14 || (k == 13 && hi && m) || (k == 15 && m)) {
            uint16_t *q = hi ? &z.u : &z.x;
            if (k == 13 || k == 15) { a = ea(m); z.t += m == 3 ? 6 : 5; if (k == 13) { ld16(D()); w16(a, D()); } else { ld16(*q); w16(a, *q); } return; }
            int bs = k == 3 || (k == 12 && !hi) ? 4 : 3; if (m == 0) { v = f16(); z.t += bs; } else { a = ea(m); v = r16(a); z.t += bs + (m == 3 ? 3 : 2); }
            if (k == 3) sD(hi ? add16(D(), v) : sub16(D(), v)); else if (k == 12) { if (hi) sD(ld16(v)); else sub16(z.x, v); } else *q = ld16(v); return;
        }
        if (k == 13) {
            if (hi) { z.t += 2; return; }
            if (m == 0) { v = (int8_t)f8(); pS16(z.pc); z.pc += v; z.t += 7; return; }
            a = ea(m); pS16(z.pc); z.pc = a; z.t += m == 3 ? 8 : 7; return;
        }
        if ((k == 7 || k == 15) && m == 0) { z.t += 2; return; }
        if (k == 7) { a = ea(m); z.t += m == 3 ? 5 : 4; ld8(*r); wrb(a, *r); return; }
        if (m == 0) { v = f8(); z.t += 2; } else { a = ea(m); v = rdb(a); z.t += m == 3 ? 5 : 4; }
        switch (k) { case 0: *r = sub8(*r, v, 0); break; case 1: sub8(*r, v, 0); break; case 2: *r = sub8(*r, v, z.cc & 1); break; case 4: *r = ld8(*r & v); break; case 5: ld8(*r & v); break; case 6: *r = ld8(v); break; case 8: *r = ld8(*r ^ v); break; case 9: *r = add8(*r, v, z.cc & 1); break; case 10: *r = ld8(*r | v); break; case 11: *r = add8(*r, v, 0); break; }
        return;
    }
    if (o >> 4 == 2) { v = (int8_t)f8(); z.t += 3; if (cond(k)) z.pc += v; return; }
    switch (o) {
    case 0x13: z.t += 4; z.wait = 1; break;
    case 0x16: v = f16(); z.pc += v; z.t += 5; break; case 0x17: v = f16(); pS16(z.pc); z.pc += v; z.t += 9; break;
    case 0x19: { int lo = z.a & 15, h = z.a >> 4, c = 0; if (z.cc & H || lo > 9) c = 6; if (z.cc & C || h > 9 || (h > 8 && lo > 9)) c |= 0x60; v = z.a + c; z.a = v; fl(N | Z | C, nz8(v) | (z.cc & C) | (v >> 8 & 1)); z.t += 2; break; }
    case 0x1a: z.cc |= f8(); z.t += 3; break; case 0x1c: z.cc &= f8(); z.t += 3; break;
    case 0x1d: z.a = z.b & 128 ? 255 : 0; fl(N | Z, nz16(D())); z.t += 2; break;
    case 0x1e: { v = f8(); int p = gr(v >> 4), q = gr(v & 15); sr(v & 15, p); sr(v >> 4, q); z.t += 8; break; }
    case 0x1f: v = f8(); sr(v & 15, gr(v >> 4)); z.t += 6; break;
    case 0x30: z.x = idx(); fl(Z, z.x ? 0 : Z); z.t += 4; break; case 0x31: z.y = idx(); fl(Z, z.y ? 0 : Z); z.t += 4; break;
    case 0x32: { a = idx(); z.s = a; z.t += 4; break; } case 0x33: { a = idx(); z.u = a; z.t += 4; break; }
    case 0x34: v = f8(); z.t += 5 + bit(v); if (v & 128) pS16(z.pc); if (v & 64) pS16(z.u); if (v & 32) pS16(z.y); if (v & 16) pS16(z.x); if (v & 8) pS(z.dp); if (v & 4) pS(z.b); if (v & 2) pS(z.a); if (v & 1) pS(z.cc); break;
    case 0x35: v = f8(); z.t += 5 + bit(v); if (v & 1) z.cc = gS(); if (v & 2) z.a = gS(); if (v & 4) z.b = gS(); if (v & 8) z.dp = gS(); if (v & 16) z.x = gS16(); if (v & 32) z.y = gS16(); if (v & 64) z.u = gS16(); if (v & 128) z.pc = gS16(); break;
#define PU(x) wrb(--z.u, (x) & 255)
#define GU() rdb(z.u++)
    case 0x36: v = f8(); z.t += 5 + bit(v); if (v & 128) { PU(z.pc); PU(z.pc >> 8); } if (v & 64) { PU(z.s); PU(z.s >> 8); } if (v & 32) { PU(z.y); PU(z.y >> 8); } if (v & 16) { PU(z.x); PU(z.x >> 8); } if (v & 8) PU(z.dp); if (v & 4) PU(z.b); if (v & 2) PU(z.a); if (v & 1) PU(z.cc); break;
    case 0x37: v = f8(); z.t += 5 + bit(v); if (v & 1) z.cc = GU(); if (v & 2) z.a = GU(); if (v & 4) z.b = GU(); if (v & 8) z.dp = GU(); if (v & 16) { a = GU(); z.x = a << 8 | GU(); } if (v & 32) { a = GU(); z.y = a << 8 | GU(); } if (v & 64) { a = GU(); z.s = a << 8 | GU(); } if (v & 128) { a = GU(); z.pc = a << 8 | GU(); } break;
    case 0x39: z.pc = gS16(); z.t += 5; break; case 0x3a: z.x += z.b; z.t += 3; break;
    case 0x3b: z.cc = gS(); z.t += 6; if (z.cc & E) { z.a = gS(); z.b = gS(); z.dp = gS(); z.x = gS16(); z.y = gS16(); z.u = gS16(); z.t += 9; } z.pc = gS16(); break;
    case 0x3c: z.cc &= f8(); all(); z.wait = 2; z.t += 20; break;
    case 0x3d: v = z.a * z.b; sD(v); fl(Z | C, (v ? 0 : Z) | (v >> 7 & 1)); z.t += 11; break;
    case 0x3f: all(); z.cc |= F | I; z.pc = r16(0xfffa); z.t += 19; break;
    default: z.t += 2;
    }
}
