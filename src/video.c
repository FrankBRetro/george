/* GEORGE: the Dragon's screen as a picture of 320 x 200 in the machine's own planes.
   Copyright (C) 2026 Francis C Bullen. GPL-2.0-or-later: see LICENSE */
#include "george.h"

u8 *vbuf, *vmem, *vtag; u16 vofs[768];
int vplanes = 4; long vline = 160;      /* planes and bytes a line: 4 and 160 for ST low */
short vkind, vbpr = 32, vrep = 12, vrows = 16, vx0, vy0, vx1, vy1; u8 vfull, vid_new, vborder, vcss;
long tabl[256], tabr[256], tabt[256], sgtab[128][2]; u8 textg[128][12];
u32 vpixel[10];                 /* more than 8 bits a pixel: black, black, the eight colours */
static u8 vpen[10];

/* 5 x 7 dots, a row a byte: @ to _ (up, left arrow at the end), then space to ? */
static const u8 dots[64][7] = {
    {14,17,1,13,21,21,14}, {4,10,17,17,31,17,17}, {30,9,9,14,9,9,30}, {14,17,16,16,16,17,14}, {30,9,9,9,9,9,30}, {31,16,16,28,16,16,31}, {31,16,16,28,16,16,16}, {15,16,16,19,17,17,15},
    {17,17,17,31,17,17,17}, {14,4,4,4,4,4,14}, {1,1,1,1,1,17,14}, {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31}, {17,27,21,21,17,17,17}, {17,25,21,19,17,17,17}, {31,17,17,17,17,17,31},
    {30,17,17,30,16,16,16}, {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17}, {14,17,8,4,2,17,14}, {31,4,4,4,4,4,4}, {17,17,17,17,17,17,14}, {17,17,17,10,10,4,4}, {17,17,17,21,21,27,17},
    {17,17,10,4,10,17,17}, {17,17,10,4,4,4,4}, {31,1,2,4,8,16,31}, {28,16,16,16,16,16,28}, {16,16,8,4,2,1,1}, {7,1,1,1,1,1,7}, {4,14,21,4,4,4,4}, {0,4,8,31,8,4,0},
    {0,0,0,0,0,0,0}, {4,4,4,4,4,0,4}, {10,10,10,0,0,0,0}, {10,10,27,0,27,10,10}, {4,15,16,14,1,30,4}, {25,25,2,4,8,19,19}, {8,20,20,8,21,18,13}, {12,12,12,0,0,0,0},
    {4,8,16,16,16,8,4}, {4,2,1,1,1,2,4}, {0,4,14,31,14,4,0}, {0,4,4,31,4,4,0}, {0,0,0,24,24,8,16}, {0,0,0,31,0,0,0}, {0,0,0,0,0,24,24}, {1,1,2,4,8,16,16},
    {12,18,18,18,18,18,12}, {4,12,4,4,4,4,14}, {14,17,1,14,16,16,31}, {14,17,1,6,1,17,14}, {2,6,10,31,2,2,2}, {31,16,30,1,1,17,14}, {14,16,16,30,17,17,14}, {31,1,2,4,8,16,16},
    {14,17,17,14,17,17,14}, {14,17,17,15,1,1,14}, {0,12,12,0,12,12,0}, {12,12,0,12,12,4,8}, {2,4,8,16,8,4,2}, {0,0,31,0,31,0,0}, {8,4,2,1,2,4,8}, {12,18,2,4,4,0,4} };

/* one plane: a colour is a pattern, 1 is black */
static const u8 shade[10] = { 0xff, 0xff, 0x00, 0x11, 0xee, 0xaa, 0x00, 0x44, 0x55, 0xbb };
/* the pixels in m get colour c, in all planes. A long is a byte for each of 4 planes */
static long dye(int m, int c)
{
    int p; long r = 0;
    if (vplanes == 1) return (long)(m & shade[c]) << 24;
    p = vplanes > 8 ? c : vpen[c];
    if (p & 1) r = (long)m << 24; if (p & 2) r |= (long)m << 16; if (p & 4) r |= (long)m << 8; if (p & 8) r |= m; return r;
}
static void tables(void)
{
    static const u8 four[4] = { 3, 12, 48, 192 }; static const u8 pat[4] = { 0, 1, 3, 2 };      /* one plane, 4 colours: white, two greys, black */
    int b, i, l, r, ink = vfull && vplanes == 4 ? 1 : 2 + (vkind == 0 || vkind == 5 ? (vcss ? 7 : 0) : vcss ? 4 : 0), set = 2 + (vcss ? 4 : 0);
    if (vplanes == 1 || (vplanes <= 8 && vpen[ink] == vpen[0])) ink = vplanes == 1 ? 2 : 6;     /* always readable */
    for (b = 0; b < 256; b++) tabt[b] = dye(b, ink) | dye(b ^ 255, 0);
    for (b = 0; b < 128; b++) for (i = 0; i < 2; i++)
    {
        int q = i ? b : b >> 2, m = (q & 2 ? 0xf0 : 0) | (q & 1 ? 15 : 0);
        sgtab[b][i] = dye(m, 2 + (b >> 4)) | dye(m ^ 255, 0);
    }
    if (vkind == 1) for (b = 0; b < 256; b++) tabl[b] = tabt[b];
    if (vkind == 3) for (b = 0; b < 256; b++)
    {
        for (i = l = r = 0; i < 4; i++) { if (b >> i & 1) r |= four[i]; if (b >> (i + 4) & 1) l |= four[i]; }
        tabl[b] = tabt[l]; tabr[b] = tabt[r];
    }
    if (vkind == 2 || vkind == 4) for (b = 0; b < 256; b++)
    {
        long x = 0, y = 0;
        for (i = 0; i < 4; i++)
        {
            int v = b >> (i * 2) & 3;
            if (vplanes == 1)
            {
                int p = pat[v]; if (vkind == 2) x |= (long)(p << (i * 2)) << 24;
                else { p = (p * 5) << (i & 1 ? 4 : 0); if (i > 1) x |= (long)p << 24; else y |= (long)p << 24; }
            }
            else if (vkind == 2) x |= dye(four[i], set + v);
            else if (i > 1) x |= dye(i & 1 ? 0xf0 : 15, set + v); else y |= dye(i & 1 ? 0xf0 : 15, set + v);
        }
        tabl[b] = x; tabr[b] = y;
    }
}
void video_pens(const u8 *pen, int full) { int i; for (i = 0; i < 10; i++) vpen[i] = pen[i]; vfull = (u8)full; tables(); }
/* 16 bits a pixel: RRRRRGGG GG0BBBBB; 32: 00 RR GG BB. The Falcon's and SpriNTtoMac's. r, g, b: 0-31 */
static u32 bits(int r, int g, int b)
{
    if (vplanes == 16) return (u32)r << 11 | (u32)g << 6 | (u32)b;
    return (u32)(r << 3 | r >> 2) << 16 | (u32)(g << 3 | g >> 2) << 8 | (u32)(b << 3 | b >> 2);
}
void video_init(void)
{
    static const u8 rgb[10][3] = { {0,0,0}, {0,0,0}, {3,31,3}, {31,31,8}, {4,4,24}, {24,3,6}, {31,31,31}, {2,26,18}, {31,4,31}, {31,14,2} }; int i, k;
    for (i = 0; i < 10; i++) vpixel[i] = bits(rgb[i][0], rgb[i][1], rgb[i][2]);
    for (i = 0; i < 128; i++) for (k = 0; k < 12; k++) textg[i][k] = (u8)((k > 2 && k < 10 ? dots[i & 63][k - 3] << 1 : 0) ^ (i & 64 ? 255 : 0));
    vid_new = 1;
}
/* where the first pixel of a cell is, for the 4 planes of ST low */
static void places(void)
{
    int c, n = vkind == 0 ? 512 : vrows * vbpr, h = vkind == 0 ? 12 : 8 * vrep, w = vbpr == 16 ? 2 : 1, y = 4, x = 4;
    for (c = 0; c < n; c++)
    {
        vofs[c] = (u16)(y * 160 + (x >> 1) * 8 + (x & 1)); x += w; if (x == 36) { x = 4; y += h; }
    }
}
/* The mode or the address has changed. Many programs draw a second picture and then show it: then only what differs is drawn. */
void video_mode(void)
{
    static const u8 rep[8] = { 12, 3, 3, 2, 2, 1, 1, 1 }; static u8 was_full, was_css; static int was_planes;
    int m = pia_d[3] & pia_dir[3], v = sam & 7, kind, bpr = 32, i, n; long base = (long)(sam >> 3 & 127) << 9, size; u8 *mem, *tag;
    vid_new = 0;
    if (!(m & 0x80)) kind = v ? 5 : 0;
    else { i = m >> 4 & 7; kind = i & 1 ? 1 : 2; if (i == 0 || i == 1 || i == 3 || i == 5) { kind += 2; bpr = 16; } }
    n = vkind == 0 ? 512 : vrows * 8 * vbpr;
    for (i = 0; i < n; i++) vtag[i] &= ~TG_SCR;
    size = kind == 0 ? 512 : (long)(192 / rep[v]) * bpr; if (base < 0x8000 && base + size > 0x8000) base = 0x8000 - size;
    mem = MEM(base); tag = TAG(base); vborder = (u8)(m & 0x80 ? m & 8 ? 2 : 1 : 0);
    if (kind == vkind && bpr == vbpr && (kind == 0 || rep[v] == vrep) && was_full == vfull && was_planes == vplanes && was_css == (m & 8))
    {
        if (mem == vmem)
        {
            for (i = 0; i < n; i++) tag[i] |= TG_SCR;
            return;                                     /* what is in the queue is drawn, and marked again */
        }
        {
            u16 *q = scrq_end, *e = scrq; static u8 in[768]; long *a, *b, d; int r, c, k, cells = kind == 0 ? 512 : n >> 3, l = bpr >> 2;
            for (; e < q; e++) in[*e] = 1;
            for (i = 0; i < n; i++) tag[i] |= TG_SCR;
            for (r = 0; r < cells; r += bpr) for (c = 0; c < l; c++)
            {
                if (kind == 0) { a = (long *)(vmem + r) + c; b = (long *)(mem + r) + c; d = *a ^ *b; }
                else
                {
                    a = (long *)(vmem + r * 8) + c; b = (long *)(mem + r * 8) + c; d = 0;
                    for (k = 0; k < 8; k++) { d |= *a ^ *b; a += l; b += l; }
                }
                if (d) for (k = 0; k < 4; k++, d <<= 8) if (d & 0xff000000L) in[r + c * 4 + k] = 1;
            }
            for (q = scrq, i = 0; i < cells; i++) if (in[i]) { in[i] = 0; *q++ = (u16)i; }
            scrq_end = q; vmem = mem; vtag = tag; return;
        }
    }
    vkind = (short)kind; vbpr = (short)bpr; vrep = rep[v]; vrows = (short)(192 / 8 / vrep); if (kind == 0) vrows = 16;
    vmem = mem; vtag = tag; was_full = vfull; was_planes = vplanes; was_css = vcss = (u8)(m & 8);
    tables(); places(); scr_all();
}
/* a line of 8 pixels, for any number of planes */
static u8 *emit(u8 *d, long x)
{
    int k; u8 *t = d;
    if (vplanes > 8)
    {
        u16 *w = (u16 *)d; u32 *l = (u32 *)d, v; int a = (int)(x >> 24 & 255), b = (int)(x >> 16 & 255), c = (int)(x >> 8 & 255), e = (int)(x & 255);
        for (k = 128; k; k >>= 1) 
        {
            v = vpixel[(a & k ? 1 : 0) | (b & k ? 2 : 0) | (c & k ? 4 : 0) | (e & k ? 8 : 0)];
            if (vplanes == 16) *w++ = (u16)v; else *l++ = v;
        }
        return d;
    }
    for (k = 0; k < vplanes && k < 4; k++) { *t = (u8)(x >> 24); x <<= 8; t += 2; }
    if (vplanes == 8) { u8 h = d[0] & d[2] & d[4] & d[6]; d[8] = d[10] = d[12] = d[14] = h; }   /* black may be 255: then nothing else has 15 */
    return d;
}
static void draw_any(u16 *q, u16 *e)
{
    int wide = vbpr == 16;
    for (; q < e; q++)
    {
        int c = *q, col = c & (vbpr - 1), row = (c - col) / vbpr, r, i, x = (wide ? col * 2 : col) + 4, n = vkind == 0 ? 1 : 8, y = 4 + row * (vkind == 0 ? 12 : 8 * vrep), o = vkind == 0 ? c : row * 8 * vbpr + col;
        u8 *d = vbuf + y * vline + (vplanes > 8 ? x * (long)vplanes : (x >> 1) * 2L * vplanes + (x & 1)), *d2;
        d2 = vplanes > 8 ? d + vplanes : x & 1 ? d - 1 + 2 * vplanes : d + 1;
        for (r = 0; r < n; r++, o += vbpr)
        {
            int b = vmem[o], h = vkind == 0 ? 12 : vrep; vtag[o] |= TG_SCR;
            for (i = 0; i < h; i++, y++)
            {
                if (vkind == 0 || vkind == 5) { int l = (y - 4) % 12; emit(d, b & 128 ? sgtab[b & 127][l >= 6] : tabt[textg[b][l]]); }
                else { emit(d, tabl[b]); if (wide) emit(d2, tabr[b]); }
                d += vline; d2 += vline;
            }
        }
    }
}
int video_draw(void)
{
    u16 *q = scrq, *e = scrq_end;
    if (q == e) return 0;
    scrq_end = scrq;
    if (vplanes != 4 || vline != 160) draw_any(q, e);
    else if (vkind == 5) cells_fine(q, e);
    else if (vkind == 0) cells_text(q, e);
    else if (vfull && vkind == 1 && vrep == 1 && e - q < 768) cells_one(q, e);   /* all of it: the other planes as well */
    else cells_rows(q, e);
    return 1;
}
int video_area(void)
{
    u16 *q = scrq, *e = scrq_end; int x0 = 32, y0 = 32, x1 = 0, y1 = 0, m = vbpr - 1, s = vbpr == 16 ? 4 : 5, w = vbpr == 16 ? 16 : 8, h = vkind == 0 ? 12 : 8 * vrep;
    if (q == e) return 0;
    for (; q < e; q++) { int x = *q & m, y = *q >> s; if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; }
    vx0 = (short)(x0 * w); vy0 = (short)(y0 * h); vx1 = (short)(x1 * w + w - 1); vy1 = (short)(y1 * h + h - 1); return 1;
}
