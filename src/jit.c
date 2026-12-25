/* GEORGE: compiles 6809 code to 68000 code, a block at a time.
   Copyright (C) 2026 Francis C Bullen. GPL-2.0-or-later: see LICENSE

   Registers in compiled code:
     d2 A    d3 B    d4 X    d5 U    d6 N Z V C    d7 cycles left    a2 Y    a4 S, a real address
     a3 the table of blocks for this value of DP    a5 memory    a6 tags    d0 d1 a0 a1 free

   Memory is (a5,address.w): the address as a signed word reaches all 64K, and n,X is n(a5,d4.w). DP is known when a
   block is compiled, so direct addresses are plain ones; code that changes DP goes on with another table of blocks.

   Flags: the two processors have the same condition codes, in the same bits. A pass from the end of the block to its
   start finds which are used. H is worked out only where DAA or something else can see it.

   The ports at FF00 are kept as an image in memory that is right when it is read. Where reading does something (FF02
   answers the interrupt, FF20 is the tape), compiled code calls io_read: always for addresses that are known, and for
   the others if the register points there when the block is compiled. Writes are caught by the tags.

   Modified code: compiled bytes have a tag, and a write to one throws its block away. A byte that is written a second
   time is "volatile": operands are then read from memory each time, and everything else is compared before it is run. */
#include "george.h"
#include "ztab.h"

#define FC 1
#define FV 2
#define FZ 4
#define FN 8
#define FH 16
#define NZ (FN | FZ)
#define NZV (FN | FZ | FV)
#define K_END 1
#define K_COND 2
#define MAXI 32
#define MAXB 200
enum { INH, IMM8, IMM16, DIR, IDX, EXT, REL8, REL16, RPAIR, STK };

typedef struct block
{
    struct block *next;
    u8 len, c;                  /* bytes, table */
    u16 pc;                     /* must be the last word before the code */
} BLOCK;                        /* 8 bytes */
#define ENTRY(b) ((u16 *)(b) + 4)

u8 opt_exact, opt_stack, opt_step, opt_apart, tape_trap, type_trap;     /* apart: for tests, each block goes through the table */
u8 *jit_buf; long jit_size;
u32 jit_blocks, jit_flushes, jit_kills, jit_vols;
u8 *ctx_tab[NCTX]; u8 ctx_dp[NCTX]; int nctx, ctx; static int nused;
u8 *hitmap, *volmap;
BLOCK *heads[256];
static u16 *ep, *jit_end;
static u16 seen_pc[256]; static u8 seen[256];
u8 dp_moves; static u8 dp_flushes;         /* see set_dp */
static u16 gen;                 /* changes with each flush */

/* what the first pass finds */
static u16 ipc[MAXI + 1], iop[MAXI];            /* the opcode with 100 after 10 and 200 after 11 */
static u8 ib[MAXI][5], ilen[MAXI], iuse[MAXI], idef[MAXI], ikind[MAXI], ila[MAXI], ivol[MAXI], ik[MAXI], iT[MAXI];
static int ni;
/* and the second needs */
static int cur, la, acc, cvm, xv;
static u8 *opb;                 /* the instruction from its operand on */
static int ok;                  /* where the operand begins */
static u16 *patch[MAXI + 8]; static u16 ppc[MAXI + 8]; static int npatch;
static int kn[4]; static u16 kv[4];             /* X Y U S: is the value known, or (2) only likely? */

#define W(x)    (*ep++ = (u16)(x))
#define L(x)    (*(long *)ep = (long)(x), ep += 2)
#define JSR(f)  (W(0x4eb9), L(f))
#define JMP(f)  (W(0x4ef9), L(f))
static void patch8(u16 *b) { *b |= (u16)(((u8 *)ep - (u8 *)b - 2) & 0xff); }

/* ---- blocks ---- */
static u8 *hash_at(int c, u32 pc) { return ctx_tab[c] + ((pc & 0xfff) << 3); }  /* 8 bytes: the address, 2 unused, the code */
static void hash_set(u32 pc, u8 *code) { u8 *h = hash_at(ctx, pc); *(u16 *)h = (u16)pc; *(u8 **)(h + 4) = code; }
static void empty(int c)
{
    long *h = (long *)ctx_tab[c], m = (long)t_miss; int i;
    for (i = 0; i < 512; i++)
    {
        h[1] = m; h[3] = m; h[5] = m; h[7] = m; h[9] = m; h[11] = m; h[13] = m; h[15] = m; h += 16;
    }
}
void jit_flush(void)
{
    int i; BLOCK *b;
    for (i = 0; i < 256; i++)
    {
        for (b = heads[i]; b; b = b->next)
        {
            u8 *t = TAG(b->pc); int n = b->len;
            while (n--) *t++ &= 0x7f;
        }
        heads[i] = 0; seen[i] = 255;
    }
    for (i = 0; i < nused; i++) empty(i);
    ep = (u16 *)jit_buf; jit_end = (u16 *)(jit_buf + jit_size - 7000);
    gen++; jit_flushes++;
}
void jit_forget(void)
{
    u32 *p = (u32 *)hitmap, *q = (u32 *)volmap; int n = 2048;
    while (n--)
    {
        *p++ = 0; *q++ = 0;
    }
    opt_stack = opt_exact ? 2 : 0; dp_moves = dp_flushes = 0;
    jit_flush();
}
/* The table for this DP. If there are too many, everything is thrown away; if that happens again and again,
   there is one table for all of them, and direct addresses are worked out when they are used. */
void set_dp(int dp)
{
    int i;
    zdp = (u8)dp; if (dp_moves) return;
    for (i = 0; i < nused; i++) if (ctx_dp[i] == (u8)dp) break;
    if (i == nused)
    {
        if (nused == nctx)
        {
            if (++dp_flushes > 6) { dp_moves = 1; jit_flush(); nused = 1; ctx = 0; zr[7] = (long)ctx_tab[0]; empty(0); return; }
            jit_flush(); nused = 0; i = 0;
        }
        nused++; ctx_dp[i] = (u8)dp; empty(i);
    }
    ctx = i; zr[7] = (long)ctx_tab[i];
}
static void kill(BLOCK *b, BLOCK **from)
{
    u16 *e = ENTRY(b); u8 *h = hash_at(b->c, b->pc);
    *from = b->next;
    if (*(u8 **)(h + 4) == (u8 *)e) *(long *)(h + 4) = (long)t_miss;
    e[0] = 0x4eb9; *(long *)(e + 1) = (long)t_relink;
    jit_kills++; flush_cache();
}
/* a compiled byte is about to change */
void code_write(u32 addr)
{
    int o = (int)(addr & 0xffff), p, i; BLOCK *b, **f; u8 m = (u8)(1 << (o & 7));
    for (i = 0; i < 2; i++)
    {
        p = (o >> 8) - i; if (p < 0) break;
        for (f = &heads[p]; (b = *f) != 0; )
            if (o >= b->pc && o < (int)b->pc + b->len) kill(b, f); else f = &b->next;
    }
    *TAG(o) &= 0x7f;
    if (hitmap[o >> 3] & m)
    {
        if (!(volmap[o >> 3] & m)) jit_vols++;
        volmap[o >> 3] |= m;
    }
    hitmap[o >> 3] |= m;
}
#define VOL(a) (volmap[((a) & 0xffff) >> 3] >> ((a) & 7) & 1)

/* ---- decoding ---- */
static int d_op, d_k, d_len, d_t, d_use, d_def, d_kind;
static int bits(int m) { int n = 0; if (m & 1) n = 1; if (m & 2) n++; if (m & 4) n++; if (m & 8) n++; if (m & 16) n += 2; if (m & 32) n += 2; if (m & 64) n += 2; if (m & 128) n += 2; return n; }
static void decode(const u8 *p)
{
    int k = 0, o = p[0], q;
    if (o == 0x10 || o == 0x11)
    {
        o = (o - 0x0f) << 8 | p[1]; k = 1;
    }
    d_op = o; k++; d_k = k;
    d_t = m_t[o]; d_use = m_use[o]; d_def = m_def[o]; d_kind = m_kind[o];
    switch (m_mode[o])
    {
    case INH: d_len = k; break;
    case IMM16: case EXT: case REL16: d_len = k + 2; break;
    case IDX:
        q = p[k]; d_len = k + 1;
        if (q & 0x80)
        {
            d_len += ix_len[q & 15]; d_t += ix_t[q & 15]; if (q & 16) d_t += 3;
        }
        else d_t++;
        break;
    case RPAIR:
        q = p[k]; d_len = k + 1;
        if (o == 0x1f)
        {
            if ((q >> 4) == 10) d_use = 31;
            q &= 15; if (q == 10 || q == 11 || q == 5) { d_kind = K_END; d_use = 31; }
        }
        else if ((q >> 4) == 10 || (q >> 4) == 11 || (q >> 4) == 5 || (q & 15) == 10 || (q & 15) == 11 || (q & 15) == 5) { d_kind = K_END; d_use = 31; }
        break;
    case STK:
        q = p[k]; d_len = k + 1; d_t += bits(q);
        if (o & 1) { if (q & 0x89) { d_kind = K_END; if (q & 1) d_use = 31; } }
        else if (q & 1) d_use = 31;
        break;
    default:
        d_len = k + 1;
        if (o == 0x1c && (p[1] & 0x50) == 0x50) d_kind = 0;             /* no interrupt can get through */
    }
}
#define DEFLIVE (opt_exact ? 31 : FC | FZ | FN)
/* Which flags the code at a uses before it sets them. Both ways of a branch are followed, not very far.
   What is found is kept in a small table until the next flush. */
static int budget;
static u16 rel(u32 a, const u8 *p, int k, int n) { if (n == k + 1) return (u16)(a + n + (s8)p[k]); return (u16)(a + n + (p[k] << 8 | p[k + 1])); }
static int follow(u32 a, int dead, int deep)
{
    int live = 0, n, o; const u8 *p;
    for (n = 0; n < 12 && budget > 0; n++)
    {
        budget--; a &= 0xffff; if (a >= 0xff00) break;
        p = MEM(a); decode(p); o = d_op;
        live |= d_use & ~dead; dead |= d_def;
        if ((dead & 15) == 15) return live;
        if (d_kind & K_END)
        {
            if (o == 0x7e || o == 0xbd)
            {
                a = p[1] << 8 | p[2]; continue;
            }
            if (o == 0x20 || o == 0x16 || o == 0x8d || o == 0x17)
            {
                a = rel(a, p, 1, d_len); continue;
            }
            break;
        }
        if (d_kind & K_COND)
        {
            u32 t = rel(a, p, d_k, d_len); int l = d_len;
            if (!deep)
            {
                live |= DEFLIVE & ~dead; return live;
            }
            live |= follow(t, dead, deep - 1); a += l; continue;
        }
        a += d_len;
    }
    return live | (DEFLIVE & ~dead);
}
static int peek(u32 a)
{
    int i = (int)(a & 255), l;
    if (opt_step || opt_exact) return 31;               /* that code may still change */
    a &= 0xffff;
    if (seen_pc[i] == (u16)a && seen[i] != 255) return seen[i];
    budget = 40; l = follow(a, 0, 3);
    seen_pc[i] = (u16)a; seen[i] = (u8)l; return l;
}
static u16 target(int i) { if (ilen[i] == ik[i] + 2 && iop[i] >= 0x70 && m_mode[iop[i]] == EXT) return (u16)(ib[i][ik[i]] << 8 | ib[i][ik[i] + 1]); return rel(ipc[i], ib[i], ik[i], ilen[i]); }

/* ---- small pieces of code ---- */
/* after a call that may end the block: the next address, the cycles so far */
static int mark;                /* 8000: this write may leave the block before its flags are made: N and Z of the value, V = 0; C000: those of CLR */
static void words(void) { W(ipc[cur] + ilen[cur]); W(acc | mark); }
static void compose(int d) { W(0x1f02); W(0x1f43); W(1); W(0x301f | d << 9); }          /* A and B as a word in d0 or d1, with its flags */
static void decompose(void) { W(0x3f00); W(0x141f); W(0x1600); }                        /* d0 -> A, B */
static void sp_d0(void) { W(0x200c); W(0x90b9); L(&spbase); }
static int volk(int k) { return ivol[cur] && VOL(ipc[cur] + ok + k); }
#define HERE(k) (MEM(ipc[cur]) + ok + (k))

/* where an operand is */
enum { E_REG, E_ABS, E_S, E_IMM, E_VAL };       /* register + small offset; known address; offset from S; in the program; in d0 already */
static int eak, ear, ead; static u32 eaa; static int eio;       /* ear: 0-7 data, 8-15 address register; eio: may be a port */
static void ea_d0(void)                         /* the address itself */
{
    if (eak == E_ABS) { W(0x303c); W(eaa); return; }
    if (eak == E_S) { sp_d0(); }
    else if (ear) W(0x3000 | ear);
    if (ead > 0 && ead <= 8) W(0x5040 | (ead & 7) << 9); else if (ead < 0 && ead >= -8) W(0x5140 | (-ead & 7) << 9); else if (ead) { W(0x0640); W(ead); }
    eak = E_REG; ear = 0; ead = 0;
}
/* op with the operand's byte k as its source */
static void src(int op, int k)
{
    switch (eak)
    {
    case E_REG: W(op | 0x35); W((ear << 12) | ((ead + k) & 0xff)); break;
    case E_ABS: W(op | 0x39); L(MEM(eaa + k)); break;
    case E_S: W(op | 0x2c); W(ead + k); break;
    case E_IMM: if (volk(k)) { W(op | 0x39); L(HERE(k)); } else { W(op | 0x3c); W(opb[k]); } break;
    default: W(op);
    }
}
static const u8 ixr[4] = { 4, 10, 5, 0 };       /* X d4, Y a2, U d5 */
static void ld16(int d);
/* works out the operand's address */
static void ea(void)
{
    int m = m_mode[iop[cur]], q, r, y, v = 0, s; u8 *o = opb;
    eio = opt_exact; ead = 0;
    switch (m)
    {
    case IMM8: case IMM16: eak = E_IMM; return;
    case DIR:
        if (dp_moves)                                   /* DP is not known: at run time */
        {
            W(0x3039); L(&zdpw); W(0x103c); W(o[0]); eak = E_REG; ear = 0; if (zdp == 0xff) eio = 1; return;
        }
        eak = E_ABS; eaa = (u32)zdp << 8 | o[0]; return;
    case EXT:
        if (volk(0) || volk(1)) { W(0x1f39); L(HERE(0)); W(0x1f79); L(HERE(1)); W(1); W(0x301f); eak = E_REG; ear = 0; eio = 1; return; }
        eak = E_ABS; eaa = (u32)o[0] << 8 | o[1]; return;
    }
    q = o[0]; r = q >> 5 & 3; s = r == 3; eak = E_REG; ear = ixr[r];
    if (!(q & 0x80)) { v = q & 31; if (v > 15) v -= 32; y = 8; }
    else y = q & 15;
    if (y == 8 && q & 0x80) v = (s8)o[1]; else if (y == 9) v = (short)(o[1] << 8 | o[2]);
    switch (y)
    {
    case 0: case 1: case 2: case 3:                     /* ,R+ ,R++ ,-R ,--R: the register moves first, so the flags are the operand's */
        v = y & 1 ? 2 : 1;
        if (s) { W((y < 2 ? 0x508c : 0x518c) | v << 9); eak = E_S; ead = y < 2 ? -v : 0; break; }
        if (y < 2) { if (kn[r] != 1) { W(0x3000 | ear); } W((ear > 7 ? 0x5048 : 0x5040) | v << 9 | (ear & 7)); }
        else W((ear > 7 ? 0x5148 : 0x5140) | v << 9 | (ear & 7));
        if (kn[r]) { kv[r] = (u16)(y < 2 ? kv[r] + v : kv[r] - v); if (kn[r] == 1) { eak = E_ABS; eaa = (u16)(y < 2 ? kv[r] - v : kv[r]); break; } if ((u16)(kv[r] - 4) >= 0xfef8) eio = 1; }
        if (y < 2) ear = 0;
        break;
    case 4: case 8: case 9:
        if (s) { eak = E_S; ead = v; break; }
        if (kn[r] == 1) { eak = E_ABS; eaa = (u16)(kv[r] + v); break; }
        if (kn[r] == 2 && (u16)(kv[r] + v) >= 0xff00) eio = 1;
        ead = v; if (v < -128 || v > 126) ea_d0();
        break;
    case 5: case 6: case 11:
        if (kn[r] == 2 && kv[r] >= 0xff00) eio = 1;
        if (s) { sp_d0(); W(0x3200); }
        if (y == 11) compose(0); else { W(0x1000 | (y == 5 ? 3 : 2)); W(0x4880); }
        W(0xd040 | (s ? 1 : ear)); ear = 0; break;
    case 12: eak = E_ABS; eaa = (u16)(ipc[cur] + ilen[cur] + (s8)o[1]); break;
    case 13: eak = E_ABS; eaa = (u16)(ipc[cur] + ilen[cur] + (o[1] << 8 | o[2])); break;
    default: eak = E_ABS; eaa = (u32)o[1] << 8 | o[2]; break;                           /* [address] */
    }
    if (q & 0x80 && q & 0x10) { int k = eio; ld16(0); eak = E_REG; ear = 0; ead = 0; eio = k; }
}
/* a port: the byte comes from io_read. Which addresses need it when they are known: see machine.c */
static int port(u32 a) { a &= 0xffff; if (a < 0xff00 || a >= 0xff40) return 0; if (a & 0x1c) return 1; if ((a & 0x23) == 2) return 1; return (a & 0x23) == 0x20 && tape_in; }
static void rdio(int k)
{
    if (eak == E_ABS) { W(0x303c); W(eaa + k); } else { ea_d0(); if (k) W(0x5240); }
    JSR(t_rdio); W(acc); eak = E_VAL;
}
static int isio(void) { return (eak == E_ABS && port(eaa)) || (eak == E_REG && eio); }
static void ea8(void) { ea(); if (isio()) rdio(0); }
/* 16 bits -> data register d, with N and Z; the operand's place is still valid if it is not in d */
static void ld16(int d)
{
    if (eak == E_IMM && !volk(0) && !volk(1)) { W(0x303c | d << 9); W(opb[0] << 8 | opb[1]); return; }
    if (eak == E_ABS && !(eaa & 1) && !port(eaa) && !port(eaa + 1)) { W(0x3039 | d << 9); L(MEM(eaa)); return; }
    if ((eak == E_REG && eio) || (eak == E_ABS && (port(eaa) || port(eaa + 1))))
    {
        ea_d0(); W(0x3f00); JSR(t_rdio); W(acc); W(0x321f); W(0x1f00); W(0x3001); W(0x5240); JSR(t_rdio); W(acc); W(0x1f40); W(1); W(0x301f | d << 9); return;
    }
    src(0x1f00, 0); src(0x1f40, 1); W(1); W(0x301f | d << 9);
}

/* ---- flags ---- */
#define SR_D6() W(op_movesr | 6)
/* The CCR has the flags in def. Keeps those that are used later; keep: they must be in d6, for the CCR will not last. */
static void finish(int def, int keep)
{
    int need = la & 15 & def, rest = la & 15 & ~def, u;
    def &= 15; cvm = keep ? 0 : def;
    if (!need) return;
    if (!keep && cur + 1 < ni && ikind[cur + 1] & K_COND && !(ila[cur + 1] & def))
    {
        u = iuse[cur + 1]; if (!(u & ~def)) return;     /* the branch that follows is all they are for */
    }
    if (!rest) { SR_D6(); return; }
    W(op_movesr); W(0x0200); W(def); W(0x0206); W(~def & 15); W(0x8c00); cvm = 0;
}
static void carry_x(void) { if (!xv) W(0xe20e); }       /* X = C: lsr.b #1,d6; d6 is set anew afterwards */
static void flags_d(int keep)                           /* N and Z of D, V = 0 */
{
    if (!(la & NZ)) { if (la & FV) { W(0x4a02); finish(NZV, keep); } return; }
    if (!(la & (FN | FV))) { W(0x1002); W(0x8003); } else compose(0);
    finish(NZV, keep);
}

/* ---- writing ---- */
static u16 *w_ok; static u16 *w_end;
/* the slow way: d1 is the value, d0 the address */
static void slow(int v, int two)
{
    int k = eak, r = ear, d = ead;
    if (two) { if (v < 0) compose(1); else if (v != 1) W(0x3200 | v); } else if (v != 1) W(0x1200 | v);
    ea_d0(); eak = k; ear = r; ead = d;
    JSR(two ? t_wtrap16 : t_wtrap); words();
}
static void st8(int v)                                  /* data register v, not d0 */
{
    u16 *b, *c;
    if (eak == E_ABS)
    {
        if (eaa >= 0xff00)
        {
            if (v != 1) W(0x1200 | v);
            if (eaa == 0xff20 && (pia_c[2] & 4)) { JSR(t_dac); W(acc); return; }
            W(0x303c); W(eaa); JSR(t_wtrap); words(); return;
        }
        if (eaa >= 0x8000) return;                      /* the ROM */
        W(0x4a39); L(TAG(eaa)); b = ep; W(0x6700); slow(v, 0); c = ep; W(0x6000);
        patch8(b); W(0x13c0 | v); L(MEM(eaa)); patch8(c); return;
    }
    if (eak == E_S)
    {
        if (opt_stack) { slow(v, 0); return; }
        W(0x1940 | v); W(ead); return;
    }
    W(0x4a36); W(ear << 12 | (ead & 0xff)); b = ep; W(0x6700); slow(v, 0); c = ep; W(0x6000);
    patch8(b); W(0x1b80 | v); W(ear << 12 | (ead & 0xff)); patch8(c);
}
static void st16(int v)                                 /* a word in data register v, or D if v is -1 */
{
    u16 *b, *c;
    if (eak == E_ABS)
    {
        if (eaa >= 0xfeff) { slow(v, 1); return; }
        if (eaa >= 0x8000) return;
        if (!(eaa & 1)) { W(0x4a79); L(TAG(eaa)); b = ep; W(0x6700); }
        else { u16 *e; W(0x4a39); L(TAG(eaa)); e = ep; W(0x6600); W(0x4a39); L(TAG(eaa + 1)); b = ep; W(0x6700); patch8(e); }
        slow(v, 1); c = ep; W(0x6000); patch8(b);
        if (v < 0) { W(0x13c2); L(MEM(eaa)); W(0x13c3); L(MEM(eaa + 1)); }
        else if (!(eaa & 1)) { W(0x33c0 | v); L(MEM(eaa)); }
        else { W(0x3f00 | v); W(0x13df); L(MEM(eaa)); W(0x13c0 | v); L(MEM(eaa + 1)); }
        patch8(c); return;
    }
    if (eak == E_S)
    {
        if (opt_stack) { slow(v, 1); return; }
        if (v < 0) { W(0x1942); W(ead); W(0x1943); W(ead + 1); } else { W(0x3f00 | v); W(0x195f); W(ead); W(0x1940 | v); W(ead + 1); }
        return;
    }
    {
        u16 x = (u16)(ear << 12 | (ead & 0xff)), y = (u16)(ear << 12 | ((ead + 1) & 0xff)), *e;
        W(0x4a36); W(x); e = ep; W(0x6600); W(0x4a36); W(y); b = ep; W(0x6700); patch8(e);
        slow(v, 1); c = ep; W(0x6000); patch8(b);
        if (v < 0) { W(0x1b82); W(x); W(0x1b83); W(y); } else { W(0x3f00 | v); W(0x1b9f); W(x); W(0x1b80 | v); W(y); }
        patch8(c);
    }
}

/* ---- the way out of a block ---- */
static void charge(int t) { if (t > 0 && t <= 8) W(0x5147 | (t & 7) << 9); else { W(0x0447); W(t); } }
/* to an address that is known; t: cycles of the block up to here */
static void leave(u32 to, int t)
{
    to &= 0xffff; charge(t);
    if (opt_step || opt_apart || to >= 0xff00) { W(0x303c); W(to); JMP(t_disp); return; }
    if (to <= ipc[cur] || (to ^ ipc[cur]) & 0xf800)     /* back: here loops are interrupted. And every 2K, for a program that has gone astray */
    {
        W(0x6a00); patch[npatch] = ep; ppc[npatch++] = (u16)to; W(0);
        W(0x303c); W(to); JMP(t_exitpc);
    }
    else { W(0x6000); patch[npatch] = ep; ppc[npatch++] = (u16)to; W(0); }
}
static void push_ret(u32 to, int known)
{
    u32 v = ipc[cur] + ilen[cur];
    if (opt_stack > 1 && known)                         /* the stack may lie in code */
    {
        W(0x558c); W(0x323c); W(v); sp_d0(); JSR(t_wtrap16); W(to); W(acc);
        return;
    }
    W(0x193c); W(v & 255); W(0x193c); W(v >> 8 & 255);
}
static void cop(void) { JSR(t_cop); W(iop[cur]); W(opb[0]); words(); cvm = 0; }

/* ---- registers by the number that TFR and EXG use: D X Y U S PC - - A B CC DP ---- */
static void getr(int r, int d)                          /* -> d0 or d1, always 16 bits */
{
    switch (r)
    {
    case 0: compose(d); break; case 1: W(0x3004 | d << 9); break; case 2: W(0x300a | d << 9); break; case 3: W(0x3005 | d << 9); break;
    case 4: if (d) W(0x3f00); sp_d0(); if (d) { W(0x3200); W(0x301f); } break;
    case 5: W(0x303c | d << 9); W(ipc[cur] + ilen[cur]); break;
    case 8: case 9: W(0x70ff | d << 9); W(0x1000 | d << 9 | (r == 8 ? 2 : 3)); break;
    case 10: W(0x7000 | d << 9); W(0x1006 | d << 9); W(0x0200 | d); W(15); W(0x8039 | d << 9); L(&cchi); break;
    case 11: W(0x70ff | d << 9); W(0x1039 | d << 9); L(&zdp); break;
    default: W(0x70ff | d << 9);
    }
}
static void setr(int r, int d)                          /* not S, PC, CC, DP */
{
    switch (r)
    {
    case 0: if (d) W(0x3001); decompose(); break; case 1: W(0x3800 | d); break; case 2: W(0x3440 | d); break; case 3: W(0x3a00 | d); break;
    case 4: if (d) W(0x3001); JSR(t_setsp); words(); break;
    case 8: W(0x1400 | d); break; case 9: W(0x1600 | d); break;
    }
}
static const s8 kreg[8] = { -1, 0, 1, 2, 3, -1, -1, -1 };
static void forget(int r) { if (r < 8 && kreg[r] >= 0) kn[kreg[r]] = 0; }

/* ---- instructions ---- */
static void alu8(int o)
{
    int k = o & 15, r = o & 0x40 ? 3 : 2, xin = xv, u;
    xv = 0;
    if (k == 7)                                         /* ST */
    {
        ea(); mark = 0x8000; st8(r); mark = 0; if (la & NZV) W(0x4a00 | r); finish(NZV, 0); return;
    }
    ea8(); if (eak == E_VAL || m_mode[o] == IDX) xin = 0;
    if ((k == 9 || k == 11) && la & FH)
    {
        src(0x1200, 0); W(0x1000 | r); W(0xb300);       /* d1 operand, d0 = register ^ operand */
        if (k == 9) { xv = xin; carry_x(); W(0xb201); W(0xd101 | r << 9); } else W(0xd001 | r << 9);
        SR_D6(); W(0xb100 | r << 9); W(0x0200); W(0x10); W(0xd000); W(0x0239); W(0xdf); L(&cchi); W(0x8139); L(&cchi); cvm = 0; xv = 0; return;
    }
    switch (k)
    {
    case 0: src(0x9000 | r << 9, 0); finish(15, 0); xv = 1; return;
    case 1: src(0xb000 | r << 9, 0); finish(15, 0); return;
    case 11: src(0xd000 | r << 9, 0); finish(15, 0); xv = 1; return;
    case 2: case 9:
        u = 1; src(0x1200, 0); xv = xin; carry_x(); if (la & FZ) W(0xb000);     /* cmp.b d0,d0: Z, and X stays */
        W((k == 2 ? 0x9100 : 0xd100) | r << 9 | u); finish(15, 0); xv = 1; return;
    case 4: src(0xc000 | r << 9, 0); break;
    case 5: src(0x1200, 0); W(0xc200 | r); break;
    case 6: src(0x1000 | r << 9, 0); xv = xin; break;
    case 8: if (eak == E_IMM && !volk(0)) { W(0x0a00 | r); W(opb[0]); } else { src(0x1200, 0); W(0xb300 | r); } break;
    case 10: src(0x8000 | r << 9, 0); break;
    }
    finish(NZV, 0);
}
/* NEG and its neighbours on data register r */
static void rmw(int k, int r, int keep)
{
    int xin = xv;
    xv = 0;
    switch (k)
    {
    case 0: W(0x4400 | r); finish(15, keep); xv = 1; break;
    case 3: W(0x4600 | r); if (la & 15) { SR_D6(); if (la & FC) { W(0x0006); W(1); } } cvm = 0; break;
    case 4: W(0xe208 | r); finish(NZ | FC, keep); xv = 1; break;
    case 6: xv = xin; if (!xv) { if (la & FV) { W(0x1006); W(0xe208); } else carry_x(); } W(0xe210 | r); finish(NZ | FC, keep); xv = 1; break;
    case 7: W(0xe200 | r); finish(NZ | FC, keep); xv = 1; break;
    case 8: W(0xe300 | r); finish(15, keep); xv = 1; break;
    case 9: xv = xin; carry_x(); W(0xe310 | r); if (la & FV) { SR_D6(); JSR(t_rolv); cvm = 0; } else finish(NZ | FC, keep); xv = la & FV ? 0 : 1; break;
    case 10: W(0x5300 | r); finish(NZV, keep); break;
    case 12: W(0x5200 | r); finish(NZV, keep); break;
    case 13: W(0x4a00 | r); finish(NZV, keep); break;
    case 15: W(0x4200 | r); finish(15, keep); break;
    }
}
static void rmwm(int k)
{
    ea();
    if (k == 15) { xv = 0; W(0x7200); mark = 0xc000; st8(1); mark = 0; if (la & 15) { if ((la & 15) == (la & FC)) { W(0x0206); W(14); } else { W(0x7000); finish(15, 0); } } return; }
    if (k == 13) { xv = 0; if (isio()) rdio(0); src(0x4a00, 0); finish(NZV, 0); return; }
    if (isio())
    {
        ea_d0(); W(0x3f00); JSR(t_rdio); W(acc); W(0x1200); xv = 0;
        rmw(k, 1, 1); W(0x305f); eak = E_REG; ear = 8; ead = 0; st8(1); return;
    }
    if (eak == E_REG && ear == 0) { W(0x3040); ear = 8; xv = 0; }                       /* finish needs d0 */
    if (m_mode[iop[cur]] == IDX) xv = 0;
    src(0x1200, 0);
    rmw(k, 1, 1); st8(1); xv = 0;
}
static void op16(int o)                                 /* the 16-bit loads, stores and sums; o with its page */
{
    int k = o & 0xf, pg = o >> 8, hi = o & 0x40, r, n; u32 imm = opb[0] << 8 | opb[1];
    xv = 0;
    if (k == 3 && !(pg))                                /* SUBD, ADDD: low bytes, then high ones with X; Z comes out right by itself */
    {
        ea();
        if (eak == E_REG && eio) { ld16(1); compose(0); W(hi ? 0xd041 : 0x9041); finish(15, 1); decompose(); return; }
        if (eak == E_REG && ear == 0) { W(0x3040); ear = 8; }
        src(0x1000, 0); src(hi ? 0xd600 : 0x9600, 1); W(hi ? 0xd500 : 0x9500); finish(15, 0); xv = 1; return;
    }
    if (k == 3 || (k == 12 && !hi))                     /* CMPD CMPU, CMPX CMPY CMPS */
    {
        ea(); n = k == 3 ? (pg == 1 ? 0 : 5) : pg == 0 ? 4 : pg == 1 ? 0 : 0;
        if (eak == E_IMM && !volk(0) && !volk(1))
        {
            if (n == 0) { if (k == 3) compose(0); else if (pg == 1) W(0x300a); else sp_d0(); }
            W(0x0c40 | n); W(imm); finish(15, 0); return;
        }
        ld16(1);
        if (n == 0) { if (k == 3) compose(0); else if (pg == 1) W(0x300a); else sp_d0(); }
        W(0xb041 | n << 9); finish(15, 0); return;
    }
    if (k == 12)                                        /* LDD */
    {
        ea();
        if (eak == E_REG && eio) { ld16(0); decompose(); }
        else if (eak == E_IMM && !volk(0) && !volk(1) && !imm) { W(0x4202); W(0x4203); }
        else { src(0x1400, 0); src(0x1600, 1); }
        flags_d(0); return;
    }
    if (k == 13) { ea(); mark = 0x8000; st16(-1); mark = 0; flags_d(0); return; }                                /* STD */
    /* LDX LDU LDY LDS, STX STU STY STS */
    r = pg == 0 ? (hi ? 5 : 4) : hi ? 9 : 8;            /* 8 Y, 9 S */
    if (k == 14)
    {
        ea(); n = eak == E_IMM && !volk(0) && !volk(1);
        if (r < 8) { ld16(r); finish(NZV, 0); }
        else if (r == 8) { ld16(0); W(0x3440); finish(NZV, 0); }
        else { ld16(0); if (la & NZV) { W(0x3f00); finish(NZV, 1); W(0x301f); } JSR(t_setsp); words(); cvm = 0; }
        k = r == 4 ? 0 : r == 5 ? 2 : r == 8 ? 1 : 3;
        kn[k] = 0; if (n && k < 3) { kn[k] = 1; kv[k] = (u16)imm; }
        return;
    }
    ea();
    if (r >= 8)
    {
        if (eak == E_REG && ear == 0) { W(0x3040); ear = 8; }
        if (r == 8) W(0x320a); else { sp_d0(); W(0x3200); }
        r = 1;
    }
    mark = 0x8000; st16(r); mark = 0; if (la & NZV) { W(0x4a40 | r); finish(NZV, 0); }
}
static void lea(int r)                                  /* 0 X, 1 Y, 2 S, 3 U */
{
    int q = opb[0], b = q >> 5 & 3, me = r == 2 ? 3 : r == 3 ? 2 : r, y = q & 0x80 ? q & 15 : 8, v; static const u8 to[4] = { 4, 10, 0, 5 };
    xv = 0;
    if (b == me && (y == 4 || y == 8 || y == 9) && !(q & 0x80 && q & 0x10))             /* n,X into X */
    {
        v = !(q & 0x80) ? ((q & 31) ^ 16) - 16 : y == 8 ? (s8)opb[1] : y == 9 ? (short)(opb[1] << 8 | opb[2]) : 0;
        if (r == 2) { if (v > 0 && v <= 8) W(0x508c | (v & 7) << 9); else if (v < 0 && v >= -8) W(0x518c | (-v & 7) << 9); else if (v) { W(0x49ec); W(v); } return; }
        b = to[r];
        if (b > 7) { if (v > 0 && v <= 8) W(0x5048 | (v & 7) << 9 | (b & 7)); else if (v < 0 && v >= -8) W(0x5148 | (-v & 7) << 9 | (b & 7)); else if (v) { W(0x45ea); W(v); } if (la & FZ) { W(0x300a); finish(FZ, 0); } }
        else
        {
            if (v > 0 && v <= 8) W(0x5040 | (v & 7) << 9 | b); else if (v < 0 && v >= -8) W(0x5140 | (-v & 7) << 9 | b); else if (v) { W(0x0640 | b); W(v); } else if (r != 3) W(0x4a40 | b);
            if (r != 3) finish(FZ, 0);                  /* LEAU leaves Z alone */
        }
        if (kn[me]) kv[me] = (u16)(kv[me] + v);
        return;
    }
    ea(); v = eak == E_ABS; b = (int)eaa; ea_d0();
    if (r == 2) { JSR(t_setsp); words(); return; }
    if (r == 1) W(0x3440); else W(0x3000 | to[r] << 9);
    if (la & FZ && r != 3) { if (r == 1 || v) W(0x4a40); finish(FZ, 0); }
    kn[me] = v; kv[me] = (u16)b;
}
static void psh(int m)                                  /* PSHS */
{
    u32 pc = ipc[cur] + ilen[cur];
    if (opt_stack) { if (!m) return; JSR(t_pshs); W(m); words(); cvm = 0; return; }
    if (m & 128) { W(0x193c); W(pc & 255); W(0x193c); W(pc >> 8); }
    if (m & 64) { W(0x1905); W(0x3f05); W(0x191f); }
    if (m & 32) { W(0x300a); W(0x1900); W(0x3f00); W(0x191f); }
    if (m & 16) { W(0x1904); W(0x3f04); W(0x191f); }
    if (m & 8) { W(0x1939); L(&zdp); }
    if (m & 4) W(0x1903);
    if (m & 2) W(0x1902);
    if (m & 1) { getr(10, 0); W(0x1900); }
}
/* PULS and PULU: from (a4)+ or (a0)+ */
static void pul(int m, int u)
{
    int a = u ? 0 : 4, s = 0x18 | a;
    if (m & 9)                                          /* with CC or DP */
    {
        if (u && m & 64) { cop(); JMP(t_dispi); return; }
        JSR(t_pul); W(u ? 0x37 : 0x35); W(m); words(); return;
    }
    if (u) { W(0x41f5); W(0x5000); }                    /* lea (a5,d5.w),a0 */
    if (m & 2) W(0x1400 | s);
    if (m & 4) W(0x1600 | s);
    if (m & 16) { W(0x1f00 | s); W(0x1f40 | s); W(1); W(0x381f); }
    if (m & 32) { W(0x1f00 | s); W(0x1f40 | s); W(1); W(0x345f); }
    if (m & 64) { if (u) { W(0x1f00 | s); W(0x1f40 | s); W(1); W(0x301f); } else { W(0x1f00 | s); W(0x1f40 | s); W(1); W(0x3a1f); } }
    if (m & 128 && u) { W(0x1f00 | s); W(0x1f40 | s); W(1); W(0x321f); }
    if (u) { W(0x0645); W(bits(m)); if (m & 64) JSR(t_setsp), words(); }
    if (m & 128)
    {
        if (u) { W(0x3001); charge(acc); JMP(t_disp); } else { charge(acc); JMP(t_ret); }
    }
    if (m & 16) kn[0] = 0; if (m & 32) kn[1] = 0; if (m & 64 && !u) kn[2] = 0;
    if (u && kn[2]) kv[2] = (u16)(kv[2] + bits(m));
}
/* one instruction; the block goes on after it unless it ends it */
static void one(void)
{
    int o = iop[cur], h = o >> 4 & 15, k = o & 15, cv = cvm, t; u16 *b;
    cvm = 0; t = xv; xv = 0;
    if (h == 2)                                         /* branches; the long ones after 10 */
    {
        if (k == 0) { leave(target(cur), acc); return; }
        if (k == 1) return;
        if (iuse[cur] & ~cv) { W(0x44c6); cv = 15; }
        b = ep; W(0x6000 | (k ^ 1) << 8);
        leave(target(cur), acc + (o >> 8 ? 1 : 0)); patch8(b); cvm = cv; return;
    }
    if (h >= 8 && ((k < 3 || (k > 3 && k < 12)) && !(o >> 8)))
    {
        xv = t; alu8(o); return;
    }
    if (h >= 8)
    {
        if (k == 13 && h < 12)                          /* BSR and JSR */
        {
            if (h == 8) { push_ret(target(cur), 1); leave(target(cur), acc); return; }
            ea();
            if (eak == E_ABS) { push_ret(eaa, 1); leave(eaa, acc); }
            else { ea_d0(); push_ret(0, 0); charge(acc); JMP(t_disp); }
            return;
        }
        if (m_t[o] == 2 && m_mode[o] == INH) return;    /* no such instruction */
        op16(o); return;
    }
    if (h == 0 || (h >= 4 && h < 8))
    {
        if (o >> 8) { if (o == 0x13f) goto c; return; }
        if (k == 14) { ea(); if (eak == E_ABS) leave(eaa, acc); else { ea_d0(); charge(acc); JMP(t_disp); } return; }
        if (m_t[o] == 2 && m_mode[o] == INH && h != 4 && h != 5) return;
        xv = t; if (h == 4) rmw(k, 2, 0); else if (h == 5) rmw(k, 3, 0); else rmwm(k); return;
    }
    if (o >> 8) { if ((o & 0xff) == 0x3f) goto c; return; }
    switch (o)
    {
    case 0x16: leave(target(cur), acc); break;
    case 0x17: push_ret(target(cur), 1); leave(target(cur), acc); break;
    case 0x1a: if (opb[0] & 0xf0) { W(0x0039); W(opb[0] & 0xf0); L(&cchi); } if (opb[0] & 15) { W(0x0006); W(opb[0] & 15); } break;
    case 0x1c:
        if ((opb[0] & 0xf0) != 0xf0) { W(0x0239); W(opb[0] | 15); L(&cchi); } if ((opb[0] & 15) != 15) { W(0x0206); W(opb[0] & 15); }
        if (ikind[cur] & K_END) { charge(acc); W(0x303c); W(ipc[cur] + ilen[cur]); JMP(t_dispi); } break;
    case 0x1d: W(0x4a03); W(0x5bc2); finish(NZ, 0); break;
    case 0x1f:
        h = opb[0] >> 4; k = opb[0] & 15;
        if (k == 11 && dp_moves && h != 10 && h != 5) { getr(h, 0); W(0x13c0); L(&zdpw); leave(ipc[cur] + ilen[cur], acc); break; }
        if (k == 10 || k == 11 || k == 5) { cop(); JMP(t_dispi); break; }
        if (h < 6 && k >= 8 && h == 0) { if (k == 8) W(0x1403); }                       /* TFR D,A: the low byte. D,B: nothing */
        else if (h >= 8 && h < 10 && k >= 8) { if (h != k) W(h == 8 ? 0x1602 : 0x1403); }
        else { getr(h, 0); setr(k, 0); }
        if (k < 5 && kreg[k] >= 0) { kn[kreg[k]] = 0; if (h < 5 && kreg[h] >= 0 && kreg[k] < 3) { kn[kreg[k]] = kn[kreg[h]]; kv[kreg[k]] = kv[kreg[h]]; } }
        break;
    case 0x1e:
        h = opb[0] >> 4; k = opb[0] & 15;
        if (ikind[cur] & K_END) { cop(); JMP(t_dispi); break; }
        if (h == 4 || k == 4) { cop(); break; }
        getr(h, 0); getr(k, 1); if (k == 0) { setr(k, 0); setr(h, 1); } else { setr(k, 0); setr(h, 1); }
        forget(h); forget(k); break;
    case 0x30: case 0x31: case 0x32: case 0x33: lea(o & 3); break;
    case 0x34: psh(opb[0]); break;
    case 0x35: pul(opb[0], 0); break;
    case 0x36: JSR(t_pshu); W(opb[0]); words(); kv[2] = (u16)(kv[2] - bits(opb[0])); break;
    case 0x37: pul(opb[0], 1); break;
    case 0x39: charge(acc); JMP(t_ret); break;
    case 0x3a: W(0x7000); W(0x1003); W(0xd840); kn[0] = 0; break;
    case 0x3d:
        W(0x7000); W(0x1002); W(0x7200); W(0x1203); W(0xc0c1);
        if (la & 15) { JSR(t_mulf); cvm = 0; }
        decompose(); break;
    case 0x19: cop(); break;
    case 0x12: break;
    case 0x13: case 0x3b: case 0x3c: case 0x3f:
    c:  cop(); JMP(t_dispi); break;
    }
}

/* ---- a block ---- */
static BLOCK *compile(u32 pc, int fresh)
{
    BLOCK *b; u16 *e; int i, live, single = 0, nocmp = 0, n; u32 p = pc; long d; BLOCK **h; u8 *base = MEM(pc);
    if (ep >= jit_end) jit_flush();
    if (opt_stack < 2 && pc < 0x8000)                   /* code just below the stack: watch everything that is put there */
    {
        d = (long)get_sp() - (long)pc; if (d > 0 && d < 48) { opt_stack = 2; jit_flush(); }
    }
    b = (BLOCK *)ep; e = ENTRY(b);
    /* 1: what is there */
    for (ni = 0; ni < MAXI && p - pc < MAXB && p < 0xff00; )
    {
        u8 *op = ib[ni], *s = MEM(p); int v = 0, g = 0, m = 0, md;
        op[0] = s[0]; op[1] = s[1]; op[2] = s[2]; op[3] = s[3]; op[4] = s[4]; decode(op); md = m_mode[d_op];
        for (i = 0; i < d_len; i++) if (VOL(p + i))
        {
            v = 1;                                      /* may this byte be read when it is needed? */
            if (i >= d_k && (md == IMM16 || md == EXT || (md == IMM8 && d_op != 0x1a && d_op != 0x1c && d_op != 0x3c))) m |= 1 << i; else g = 1;
        }
        if (g && ni) break;
        ipc[ni] = (u16)p; iop[ni] = (u16)d_op; ik[ni] = (u8)d_k; ilen[ni] = (u8)d_len; iuse[ni] = (u8)d_use; idef[ni] = (u8)d_def; ikind[ni] = (u8)d_kind; iT[ni] = (u8)d_t; ivol[ni] = (u8)v;
        if (v && md == EXT && (d_op == 0x7e || d_op == 0xbd)) ikind[ni] |= K_END;
        ni++; p += d_len;
        if (g) { single = 1; nocmp = m; break; }
        if (d_kind & K_END || opt_step) break;
    }
    if (!ni)                                            /* nothing can be run up here */
    {
        ni = 1; ipc[0] = (u16)pc; iop[0] = 0x12; ik[0] = 1; ilen[0] = 1; iuse[0] = 0; idef[0] = 0; ikind[0] = 0; iT[0] = 2; ivol[0] = 0; p = pc + 1;
    }
    /* 2: which flags are used, from the end */
    i = ni - 1;
    if (opt_step) live = 31;
    else if (ikind[i] & K_END)
    {
        n = iop[i]; live = DEFLIVE;
        if (!ivol[i] && (n == 0x7e || n == 0xbd || n == 0x20 || n == 0x16 || n == 0x8d || n == 0x17)) live = peek(target(i));
    }
    else live = peek(p);
    for (; i >= 0; i--)
    {
        if (ikind[i] & K_COND) live |= opt_step ? 31 : ivol[i] ? DEFLIVE : peek(target(i));
        if (opt_exact) live = 31;
        ila[i] = (u8)live; live = (live & ~idef[i]) | iuse[i];
    }
    /* 3: code */
    ep = e; npatch = 0; acc = 0; cvm = 0; xv = 0;
    kn[0] = kn[1] = kn[2] = 2; kn[3] = 0; kv[0] = rX; kv[1] = rY; kv[2] = rU;
    if ((tape_trap && (pc == ROM_BIT || pc == ROM_BYTE || pc == ROM_CSON)) || (type_trap && pc == ROM_KEY)) { W(0x303c); W(pc); JMP(t_trap); ni = 0; }
    if (single) for (i = 0; i < ilen[0]; i++)
    {
        if (nocmp >> i & 1) continue;                   /* an operand, read when it is needed */
        W(0x0c39); W(ib[0][i]); L(base + i);
        W(0x6600); patch[npatch] = ep; ppc[npatch++] = 0; W(0);
    }
    n = npatch;                                         /* so many exits are failed comparisons */
    for (cur = 0; cur < ni; cur++)
    {
        ok = ik[cur]; opb = ib[cur] + ok; la = ila[cur]; acc += iT[cur];
        one();
    }
    if (ni && !(ikind[ni - 1] & K_END)) { cur = ni - 1; leave(p, acc); }
    while (ep < e + 3) W(0x4e71);
    b->pc = (u16)pc; b->len = (u8)(single ? 1 : ni ? p - pc : 1); b->c = (u8)ctx;
    if (fresh) hash_set(pc, (u8 *)e);
    /* 4: the exits: straight to blocks that are there, else to a piece that asks for them */
    for (i = 0; i < npatch; i++)
    {
        u16 *at = patch[i]; u8 *to = 0;
        if (i >= n)
        {
            u8 *q = hash_at(ctx, ppc[i]);
            if (*(u16 *)q == ppc[i] && *(long *)(q + 4) != (long)t_miss) to = *(u8 **)(q + 4);
            d = to - (u8 *)at; if (to && d >= -32768 && d < 32768) { *at = (u16)d; continue; }
        }
        *at = (u16)((u8 *)ep - (u8 *)at);
        if (to) { JMP(to); continue; }
        JSR(i < n ? t_vmiss : t_link); d = (u8 *)(ep + 2) - (u8 *)at; W(i < n ? pc : ppc[i]); W(d);
    }
    h = &heads[pc >> 8]; b->next = *h; *h = b;
    if (!single) for (i = 0; i < b->len; i++) if (!VOL(pc + i)) *TAG(pc + i) |= TG_CODE;
    jit_blocks++; flush_cache();
    return b;
}
u8 *jit_lookup(u32 pc)
{
    BLOCK *b, *last = 0;
    pc &= 0xffff;
    if (!opt_step)                                      /* the oldest of them: later versions hang on to it */
    {
        for (b = heads[pc >> 8]; b; b = b->next) if (b->pc == (u16)pc && b->c == (u8)ctx) last = b;
        if (last) { hash_set(pc, (u8 *)ENTRY(last)); return (u8 *)ENTRY(last); }
    }
    return (u8 *)ENTRY(compile(pc, 1));
}
/* An exit asks for its block. stub: just after the JSR: the address, and how far back the branch is. */
u8 *jit_link(u16 *stub)
{
    u16 g = gen; u8 *to = jit_lookup(stub[0]), *at = (u8 *)(stub + 2) - stub[1]; long d;
    if (g == gen)
    {
        d = to - at;
        if (d >= -32768 && d < 32768) *(u16 *)at = (u16)d; else { stub[-3] = 0x4ef9; *(u8 **)(stub - 2) = to; }
        flush_cache();
    }
    return to;
}
/* A block that is gone was entered: from now on it leads to the new one. entry: 6 bytes after its start. */
u8 *jit_relink(u16 *entry)
{
    u16 g = gen; u8 *to = jit_lookup(entry[-4]);
    if (g == gen) { entry[-3] = 0x4ef9; *(u8 **)(entry - 2) = to; flush_cache(); }
    return to;
}
/* The bytes compared are different: another version of the block, after this one. */
u8 *jit_vmiss(u16 *stub)
{
    u16 g = gen; u8 *to; BLOCK *b;
    b = compile(stub[0], 0); to = (u8 *)ENTRY(b);
    if (g == gen) { u16 *s = stub - 3; s[0] = 0x4ef9; *(u8 **)(s + 1) = to; flush_cache(); }
    else hash_set(stub[0], to);
    return to;
}
