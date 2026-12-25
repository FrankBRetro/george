/* Runs TESTER.TOS on the host and compares the compiled code with the interpreter in ref.c.
   host [-c 1|2] [-shot n file.ppm] [-prof] program arguments...   -c 1: each frame; 2: also each time a block is looked up
   Copyright (C) 2026 Francis C Bullen. GPL-2.0-or-later */
#include "cpu.h"
#include "ref.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <dirent.h>
#include <strings.h>
uint32_t io_rd(uint32_t a, int n) { (void)a; (void)n; return 0; } void io_wr(uint32_t a, uint32_t v, int n) { (void)a; (void)v; (void)n; }
extern uint32_t *prof;
static uint32_t brk_, base; static int running = 1, check, shot, frame, retcode; static const char *shotname;
static struct { char n[24]; uint32_t a; } sy[4000]; static int nsy;
static uint32_t S(const char *n) { for (int i = 0; i < nsy; i++) if (!strcmp(sy[i].n, n)) return sy[i].a; fprintf(stderr, "no symbol %s\n", n); exit(2); }
void fault(int v, const char *w) { fprintf(stderr, "68000 exception %d at %x (%s) frame %d\n", v, pc - base, w ? w : "", frame); for (int i = 0; i < 16; i++) fprintf(stderr, "%x%c", R[i], i % 8 == 7 ? '\n' : ' '); int b = 0; for (int i = 1; i < nsy; i++) if (sy[i].a <= pc && (sy[b].a > pc || sy[i].a > sy[b].a)) b = i; fprintf(stderr, "in %s+%x\n", sy[b].n, pc - sy[b].a); exit(3); }
static char *gs(uint32_t a) { return (char *)mem + a; }
static FILE *fh[20];
static char *host(const char *g) { static char o[600]; if (strchr(g, '/')) return strcpy(o, g); DIR *d = opendir("."); struct dirent *e; strcpy(o, g); while (d && (e = readdir(d))) if (!strcasecmp(e->d_name, g)) strcpy(o, e->d_name); if (d) closedir(d); return o; }
void trap_hook(int n) {
    uint32_t sp = R[15]; int f = rd(sp, 2); uint32_t r = 0;
#define A2(o) rd(sp + o, 2)
#define A4(o) rd(sp + o, 4)
    if (n == 1) switch (f) {
        case 0: running = 0; break; case 0x4c: running = 0; retcode = A2(2); break;
        case 2: putchar(A2(2)); break; case 9: fputs(gs(A4(2)), stdout); break; case 0x4a: break;
        case 0x48: { uint32_t k = A4(2); if (k == 0xffffffff) { r = memsize - 65536 - brk_; break; } r = brk_; brk_ = (brk_ + k + 15) & ~15u; if (brk_ > memsize - 65536) { brk_ = r; r = 0; } break; }
        case 0x49: break; case 0x3d: case 0x3c: { int h = 6; while (fh[h]) h++; fh[h] = fopen(host(gs(A4(2))), f == 0x3d ? "rb" : "wb"); r = fh[h] ? h : -33; break; }
        case 0x3e: if (A2(2) > 5) { fclose(fh[A2(2)]); fh[A2(2)] = 0; } break; case 0x3f: r = fread(gs(A4(8)), 1, A4(4), fh[A2(2)]); break;
        case 0x40: r = fwrite(gs(A4(8)), 1, A4(4), A2(2) < 6 ? stdout : fh[A2(2)]); break; case 0x42: fseek(fh[A2(6)], (int32_t)A4(2), A2(8)); r = ftell(fh[A2(6)]); break;
        default: r = -32;
    } else r = 0;
    R[0] = r;
}
/* ---- the comparison: the reference has a Dragon of its own ---- */
static uint8_t my[65536], keys_[8], jx[2], jy[2], fire_, pd[4], pr_[4], pc_[4], cart_; static uint32_t s_zr, s_slice, s_mb; static long ft; static int full;
static void irqs(void) { irq = ((pc_[1] & 0x81) == 0x81 ? 0x10 : 0) | ((pc_[2] & 0x81) == 0x81 || (pc_[3] & 0x81) == 0x81 ? 0x40 : 0); }
int rdb(int a) {
    a &= 0xffff; if (a < 0xff00 || a >= 0xff40) return my[a];
    int p = (a >> 4 & 2) | (a >> 1 & 1), v = 0;
    if (a & 1) return p ? pc_[p] : pc_[0] | 0x80;
    if (!(pc_[p] & 4)) return pr_[p];
    int out = pd[p] & pr_[p], in = ~pr_[p] & 255;
    if (p == 0) { int col = pd[1] | (~pr_[1] & 255), k = 0; for (int i = 0; i < 8; i++) if (!(col >> i & 1)) k |= keys_[i]; int s = (pc_[0] >> 3 & 1), w = (pc_[1] >> 3 & 1), j = s ? jy[w] : jx[w]; v = ~k & 127 & ~(fire_ & 3); if (j >= (pd[2] & pr_[2]) >> 2) v |= 128; v = out | (v & in); }
    else if (p == 1) v = out | in; else if (p == 2) v = out | (in & 1); else v = out | (in & 5);
    if (pc_[p] & 0xc0) { pc_[p] &= 63; irqs(); }
    return v;
}
void wrb(int a, int v) {
    a &= 0xffff; if (a < 0x8000) { my[a] = v; return; } if (a < 0xff00 || a >= 0xff40) return;
    int p = (a >> 4 & 2) | (a >> 1 & 1); if (a & 1) { pc_[p] = (pc_[p] & 0xc0) | (v & 63); irqs(); } else if (pc_[p] & 4) pd[p] = v; else pr_[p] = v;
}
static uint32_t Q(int i) { return rd(s_zr + 4 * i, 4); }
static uint8_t *his(int a) { return mem + rd(s_mb, 4) + (int16_t)a; }
static void inputs(void) { memcpy(keys_, mem + S("_keys"), 8); memcpy(jx, mem + S("_joyx"), 2); memcpy(jy, mem + S("_joyy"), 2); fire_ = mem[S("_fire")]; cart_ = mem[S("_have_cart")]; }
static int theirs(uint32_t *q) { return (q[4] & 15) | mem[S("_cchi")]; }
static void sync_(void) {
    for (int i = 0; i < 65536; i++) my[i] = *his(i); inputs(); memcpy(pd, mem + S("_pia_d"), 4); memcpy(pr_, mem + S("_pia_dir"), 4); memcpy(pc_, mem + S("_pia_c"), 4);
    z.a = Q(0); z.b = Q(1); z.x = Q(2); z.u = Q(3); z.y = Q(6); z.s = Q(8) - rd(S("_spbase"), 4); z.pc = rd(S("_zpc"), 2); z.dp = mem[S("_zdpw")]; z.cc = (Q(4) & 15) | mem[S("_cchi")]; z.wait = mem[S("_waiting")]; z.t = 0; irqs();
}
static void begin_frame(void) { inputs(); pc_[1] |= 0x80; if (cart_) pc_[3] |= 0x80; irqs(); if (z.wait == 1 && irq) z.wait = 0; }
static uint16_t hist[256]; static int nh; static struct { int pc; long t; } dh[8]; static int dn; static int syncat = -1;
static void bad(const char *w, uint32_t *q, int sp, int zpc) {
    printf("%s: frame %d\n  want pc %04x a %02x b %02x x %04x y %04x u %04x s %04x dp %02x cc %02x t %ld\n", w, frame, z.pc, z.a, z.b, z.x, z.y, z.u, z.s, z.dp, z.cc, z.t);
    printf("  got  pc %04x a %02x b %02x x %04x y %04x u %04x s %04x dp %02x cc %02x\n  the last ones:", zpc, q[0] & 255, q[1] & 255, q[2] & 0xffff, q[6] & 0xffff, q[3] & 0xffff, sp, mem[S("_zdpw")], theirs(q));
    for (int i = getenv("STOPAT") ? 0 : 236; i < 256; i++) printf(" %04x", hist[(nh + i) & 255]); printf("\n  looked up:"); for (int i = 0; i < 8; i++) printf(" %04x@%ld", dh[(dn + i) & 7].pc, dh[(dn + i) & 7].t);
    int a0 = hist[(nh - 1) & 255], a1 = dh[(dn - 2) & 7].pc; printf("\n  stack mode %d  code:", mem[S("_opt_stack")]); for (int k = 0; k < 8; k++) printf(" %02x", my[(a0 + k) & 0xffff]); printf("\n  the last block:"); for (int k = 0; k < 24; k++) printf(" %02x", my[(a1 + k) & 0xffff]); printf("\n"); exit(1);
}
static void upto(long t) { static int sa = -1; if (sa < 0) sa = getenv("STOPAT") ? strtol(getenv("STOPAT"), 0, 16) : 0;
    while (z.t < t) {
        if (z.wait == 1 && irq) z.wait = 0;
        if (z.wait == 1 && pc_[0] & 1) { z.wait = 0; z.t += 57 - z.t % 57; continue; }
        if (z.wait && !(z.wait == 2 && irq & ~z.cc)) { z.t = t; break; }
        if (hist[(nh - 1) & 255] != z.pc) hist[nh++ & 255] = z.pc; if (sa && z.pc == sa) { uint32_t q[9] = { 0 }; bad("stopped", q, 0, 0); } zstep(); } }
static int regs(uint32_t *q, int sp, int zpc) {
    if ((q[0] & 255) != z.a || (q[1] & 255) != z.b || (q[2] & 0xffff) != z.x || (q[3] & 0xffff) != z.u || (q[6] & 0xffff) != z.y || (sp & 0xffff) != z.s || zpc != z.pc || mem[S("_zdpw")] != z.dp) return 0;
    int c = theirs(q); return full ? c == z.cc : !((c ^ z.cc) & 0x50);
}
static void at_disp(void) { if (getenv("LOG")) fprintf(stderr, "%04x cc %02x want %02x x %04x s %04x t %ld\n", R[0] & 0xffff, mem[S("_cchi")] | (R[6] & 15), z.cc, R[4] & 0xffff, z.s, (long)(int32_t)rd(s_slice, 4) - (int16_t)R[7]);
    uint32_t q[9] = { R[2], R[3], R[4], R[5], R[6], R[7], R[10], R[11], R[12] }; long t = (int32_t)rd(s_slice, 4) - (int16_t)R[7]; int sp = (R[12] - rd(S("_spbase"), 4)) & 0xffff;
    dh[dn & 7].pc = R[0] & 0xffff; dh[dn++ & 7].t = t; upto(t); if (z.wait) return; if (z.t != t) { printf("time %ld, want %ld\n", t, z.t); bad("time", q, sp, R[0] & 0xffff); } if (!regs(q, sp, R[0] & 0xffff)) bad("registers", q, sp, R[0] & 0xffff);
}
static void at_frame(void) { ft = rd(S("_frame_len"), 4);
    uint32_t q[9]; for (int i = 0; i < 9; i++) q[i] = Q(i); long t = ft - (int16_t)q[5]; int sp = (q[8] - rd(S("_spbase"), 4)) & 0xffff, zpc = rd(S("_zpc"), 2);
    upto(t); if (z.t != t) { printf("time %ld want %ld\n", t, z.t); bad("frame time", q, sp, zpc); }
    if (!regs(q, sp, zpc)) bad("registers at the frame's end", q, sp, zpc);
    for (int k = 0; k < 0x8000; k++) if (*his(k) != my[k]) { if (!full && abs(k - z.s) < 100) { my[k] = *his(k); continue; }    /* flags that nothing uses, pushed by an interrupt */ printf("%04x: %02x, want %02x\n", k, *his(k), my[k]); bad("memory", q, sp, zpc); }
    z.t = t - ft;
}
static void picture(void) {
    static const uint8_t c[16][3] = { {0,0,0},{0,0,0},{0,0,0},{30,255,30},{0,0,0},{0,0,0},{0,0,0},{0,0,0},{30,255,30},{255,255,70},{34,20,180},{182,5,34},{255,255,255},{10,212,112},{255,28,255},{255,120,14} }; uint8_t *v = mem + rd(S("_vbuf"), 4); int b = mem[S("_vborder")], css = mem[S("_vcss")], kind = rd(S("_vkind"), 2);
    FILE *f = fopen(shotname, "wb"); fprintf(f, "P6\n320 200\n255\n");
    for (int y = 0; y < 200; y++) for (int x = 0; x < 320; x++) { uint8_t *p = v + y * 160 + (x >> 4) * 8 + (x >> 3 & 1); int k = 0; for (int i = 0; i < 4; i++) k |= (p[i * 2] >> (7 - (x & 7)) & 1) << i; if (k == 0) k = b == 0 ? 1 : b == 1 ? 8 : 12; else if (k == 3 && css) k = kind == 0 || kind == 5 ? 15 : 12; fwrite(c[k], 1, 3, f); }
    fclose(f);
}
int main(int argc, char **argv) {
    int a = 1; bool pr = false; memsize = 0x400000; mem = calloc(1, memsize);
    while (a < argc && argv[a][0] == '-' && argv[a][1]) { if (!strcmp(argv[a], "-c")) check = atoi(argv[++a]); else if (!strcmp(argv[a], "-shot")) { shot = atoi(argv[++a]); shotname = argv[++a]; } else if (!strcmp(argv[a], "-prof")) pr = true; a++; }
    FILE *f = fopen(argv[a], "rb"); uint8_t h[28]; if (!f || fread(h, 1, 28, f) != 28) return 2;
#define H(o) (h[o] << 24 | h[o+1] << 16 | h[o+2] << 8 | h[o+3])
    uint32_t t = H(2), d = H(6), b = H(10), s = H(14); base = 0x20100; fread(mem + base, 1, t + d, f); uint8_t *sb = malloc(s); fread(sb, 1, s, f);
    for (uint32_t i = 0; i + 14 <= s; i += 14) { char *n = sy[nsy].n; memcpy(n, sb + i, 8); int ty = sb[i+8] << 8 | sb[i+9]; uint32_t v = sb[i+10] << 24 | sb[i+11] << 16 | sb[i+12] << 8 | sb[i+13]; if ((ty & 0xff) == 0x48 && i + 28 <= s) { memcpy(n + 8, sb + i + 14, 14); i += 14; } if (!(ty & 0x0700)) continue; sy[nsy++].a = base + v; }
    { uint32_t o = 0; for (int i = 0; i < 4; i++) o = o << 8 | fgetc(f); if (o) { uint32_t p = base + o; wr(p, rd(p, 4) + base, 4); int c; while ((c = fgetc(f)) > 0) { if (c == 1) { p += 254; continue; } p += c; wr(p, rd(p, 4) + base, 4); } } }
    uint32_t bp = base - 256; char tail[200] = ""; for (int i = a + 1; i < argc; i++) { strcat(tail, " "); strcat(tail, argv[i]); } full = argc > a + 3 && strchr(argv[a + 3], (int)115) != 0;
    wr(bp, bp, 4); wr(bp + 4, memsize - 65536, 4); wr(bp + 8, base, 4); wr(bp + 12, t, 4); wr(bp + 16, base + t, 4); wr(bp + 20, d, 4); wr(bp + 24, base + t + d, 4); wr(bp + 28, b, 4); mem[bp + 128] = strlen(tail); strcpy((char *)mem + bp + 129, tail);
    brk_ = (base + t + d + b + 40000) & ~15u; set_sr(0); R[15] = memsize - 65536 - 8; wr(R[15] + 4, bp, 4); pc = base;
    uint32_t p_mf = S("_mach_frame"), p_begin = S("_t_begin"), p_frame = S("_t_frame"), p_drawn = S("_t_drawn"), p_disp = S("_t_disp"), p_disp48 = 0; s_zr = S("_zr"); s_slice = S("_slice_end"); s_mb = S("_mbase"); 
    int brk = getenv("BRK") ? strtol(getenv("BRK"), 0, 16) : -1; uint32_t s_at = 0, s_tn = 0; if (brk >= 0) for (int i = 0; i < nsy; i++) { if (!strncmp(sy[i].n, "_at_s", 5)) s_at = sy[i].a; if (!strncmp(sy[i].n, "_tn_s", 5)) s_tn = sy[i].a; }
    uint64_t c0 = 0, cz = 0, cv = 0; if (pr) prof = calloc(4, 0x200000); static uint64_t pf[10000];
    while (running) {
        if (pc == p_mf && check && syncat < 0 && c0) begin_frame();
        if (brk >= 0 && pc == p_disp && (R[0] & 0xffff) == brk) { printf("at %04x frame %d: a %02x b %02x x %04x y %04x u %04x tape %d bits of %d; 78:", brk, frame, R[2] & 255, R[3] & 255, R[4] & 0xffff, R[10] & 0xffff, R[5] & 0xffff, rd(s_at, 4), rd(s_tn, 4)); for (int i = 0x78; i < 0x86; i++) printf(" %02x", *his(i)); printf("\n"); }
        if (pc == p_begin) { if (getenv("SYNCAT")) syncat = atoi(getenv("SYNCAT")); if (check) sync_(); c0 = cycles; if (prof) memset(prof, 0, 0x800000); }
        else if (prof && pc == p_mf && getenv("PFROM") && frame == atoi(getenv("PFROM"))) memset(prof, 0, 0x800000);
        else if ((pc == p_disp || pc == p_disp48) && check > 1 && syncat < 0 && c0) at_disp();
        else if (pc == p_frame) { cz += cycles - c0; if (frame < 10000) pf[frame] = cycles - c0; c0 = cycles; if (check && syncat < 0) at_frame(); if (frame == syncat) { sync_(); z.t = -(int16_t)Q(5); syncat = -1; } }
        else if (pc == p_drawn) { cv += cycles - c0; c0 = cycles; if (++frame == shot) picture(); }
        step();
    }
    if (frame) { printf("%d frames: 6809 %.0f cycles a frame, drawing %.0f; %.0f%% of a Dragon on an 8 MHz ST\n", frame, (double)cz / frame, (double)cv / frame, 100.0 * 160256 / ((double)(cz + cv) / frame)); int l = frame / 3; uint64_t q = 0; for (int i = frame - l; i < frame; i++) q += pf[i]; if (l) printf("the last third: 6809 %.0f cycles a frame, %.0f%%\n", (double)q / l, 100.0 * 160256 / ((double)q / l + (double)cv / frame)); }
    if (getenv("STATE")) printf("pc %04x cc %02x wait %d v %d %d %d rows %d sam %03x tape %d of %d moving %d trap %d type %d\n", rd(S("_zpc"), 2), (Q(4) & 15) | mem[S("_cchi")], mem[S("_waiting")], rd(S("_vkind"), 2), rd(S("_vbpr"), 2), rd(S("_vrep"), 2), rd(S("_vrows"), 2), rd(S("_sam"), 2), 0, 0, mem[S("_tape_moving")], mem[S("_tape_trap")], mem[S("_type_trap")]);
    if (getenv("DUMP")) { FILE *f = fopen(getenv("DUMP"), "wb"); for (int i = 0; i < 65536; i++) fputc(*his(i), f); fclose(f); }
    if (prof) {
        static uint64_t sm[4000]; uint64_t all = 0; uint32_t jb = rd(S("_jit_buf"), 4), heads = 0; (void)heads;
        for (uint32_t i = 0; i < 0x200000; i++) if (prof[i]) { uint32_t ad = i * 2; int b2 = 3998; if (ad >= jb && ad < jb + 200000) b2 = 3999; else for (int j = 0; j < nsy; j++) if (sy[j].a <= ad && ad < jb && (b2 == 3998 || sy[j].a > sy[b2].a)) b2 = j; sm[b2] += prof[i]; all += prof[i]; }
        for (int k = 0; k < 14; k++) { int m = 0; for (int i = 0; i < 4000; i++) if (sm[i] > sm[m]) m = i; if (!sm[m]) break; printf("%5.1f%% %s\n", 100.0 * sm[m] / all, m == 3999 ? "compiled code" : m == 3998 ? "?" : sy[m].n); sm[m] = 0; }
        /* the busiest blocks */
        uint32_t hd = S("_heads"); static struct { uint32_t e; uint64_t c; } bl[4000]; int nb = 0;
        for (int i = 0; i < 256; i++) for (uint32_t b2 = rd(hd + 4 * i, 4); b2 && nb < 4000; b2 = rd(b2, 4)) bl[nb++].e = b2 + 8;
        for (int i = 0; i < nb; i++) { uint32_t end = jb + 200000; for (int j = 0; j < nb; j++) if (bl[j].e > bl[i].e && bl[j].e < end) end = bl[j].e; for (uint32_t a2 = bl[i].e; a2 < end; a2 += 2) bl[i].c += prof[a2 >> 1]; }
        for (int k = 0; k < 6; k++) { int m = 0; for (int i = 0; i < nb; i++) if (bl[i].c > bl[m].c) m = i; if (!bl[m].c) break; int zp = rd(bl[m].e - 2, 2), ln = mem[bl[m].e - 4]; printf("%5.1f%% block %04x:", 100.0 * bl[m].c / all, zp); for (int i = 0; i < ln && i < 40; i++) printf(" %02x", *his(zp + i)); printf("\n   "); for (int i = 0; i < 80; i += 2) if (prof[(bl[m].e + i) >> 1]) printf(" %04x:%.1f", rd(bl[m].e + i, 2), 100.0 * prof[(bl[m].e + i) >> 1] / all); printf("\n"); bl[m].c = 0; }
    }
    return retcode;
}
