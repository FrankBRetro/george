/* GEORGE - a Dragon 32 emulator for the Atari ST
   Copyright (C) 2026 Francis C Bullen. GPL-2.0-or-later: see LICENSE */
#ifndef GEORGE_H
#define GEORGE_H
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned long u32;
typedef signed char s8;

/* ---- m6809rt.s: the 6809's state between runs; the same nine registers as in compiled code ---- */
extern long zr[9];              /* d2-d7, a2-a4 */
#define ZLO(i)  (((u8 *)&zr[i])[3])
#define ZW(i)   (((u16 *)&zr[i])[1])
#define rA      ZLO(0)
#define rB      ZLO(1)
#define rX      ZW(2)
#define rU      ZW(3)
#define rF      ZLO(4)          /* N 8, Z 4, V 2, C 1: the same bits as in CC and in the 68000's CCR */
#define rT      (*(short *)((u8 *)&zr[5] + 2))      /* cycles left in this frame */
#define rY      ZW(6)
extern u16 zpc;
extern u8 cchi;                 /* the rest of CC: E 80, F 40, H 20, I 10 */
extern u16 zdpw;                /* DP as a high byte */
#define zdp (*(u8 *)&zdpw)
extern u8 irqline;         /* irqline: the interrupts that wait, as F 40 and I 10 */
extern u8 waiting;              /* 1 SYNC, 2 CWAI */
extern u8 *spbase;              /* a4 = spbase + S */
extern u8 *mbase, *tbase;       /* a5, a6: the middle of 64K, for an address as a signed word */
#define MEM(a)  (mbase + (short)(a))
#define TAG(a)  (tbase + (short)(a))
extern u16 zexit;               /* why run_cpu came back */
#define X_TIME  0
#define X_WAIT  1
#define X_TRAP  2
extern long slice_end;          /* cycles since the frame's start, at which d7 is 0 */
extern u8 codehit, dac_on, joycmp; extern u16 wacc;
extern u16 sndn; extern u16 sndt[]; extern u8 sndv[];   /* the sound of this frame: when, and how loud from then on */
void run_cpu(void);
void t_wtrap(void); void t_wtrap16(void); void t_rdio(void); void t_link(void); void t_relink(void); void t_vmiss(void);
void t_disp(void); void t_dispi(void); void t_exitpc(void); void t_trap(void); void t_ret(void); void t_miss(void);
void t_setsp(void); void t_cop(void); void t_mulf(void); void t_rolv(void); void t_dac(void); void t_pshu(void); void t_pshs(void); void t_pul(void);
extern u16 op_movesr;           /* move sr,d0, or move ccr,d0 on a 68010 and up */
void flush_cache(void);

/* ---- tags: one byte for each byte of memory ---- */
#define TG_SCR  1               /* shown on the screen, and drawn since it was last written */
#define TG_ROM  2
#define TG_IO   4
#define TG_CODE 128             /* part of a compiled block */

/* ---- jit.c ---- */
extern u8 opt_exact, opt_stack, opt_step, opt_apart, tape_trap, type_trap;
extern u8 *jit_buf; extern long jit_size;
extern u32 jit_blocks, jit_flushes, jit_kills, jit_vols;
#define NCTX 4                  /* a table for each value of DP that is in use */
extern u8 *ctx_tab[NCTX]; extern u8 ctx_dp[NCTX]; extern int nctx, ctx;
extern u8 *hitmap, *volmap;     /* 8K each: written once, written again */
void jit_flush(void);
void jit_forget(void);
void set_dp(int dp);
u8 *jit_lookup(u32 pc);
u8 *jit_link(u16 *stub);
u8 *jit_relink(u16 *entry);
u8 *jit_vmiss(u16 *stub);
void code_write(u32 addr);

/* ---- machine.c ---- */
#define T_LINE  57
#define T_FRAME 17784L          /* 312 lines */
#define ROM_BIT  0xbda5         /* the ROM's routines: a bit and a byte from the tape, motor on and find the leader, a key */
#define ROM_BYTE 0xbdad
#define ROM_CSON 0xbde7
#define ROM_KEY  0xbbe5
extern u8 keys[8];              /* one for each line of FF02: bits as they are read at FF00, 1 = pressed */
extern u8 joyx[2], joyy[2], fire;       /* right and left joystick, 0-63; fire: bit 0 right, bit 1 left */
extern u8 have_rom, have_cart;
extern u8 pia_d[4], pia_dir[4], pia_c[4];       /* 0A 0B 1A 1B: output, direction, control */
extern u16 sam;                 /* V 0-2, F 3-9, P 10, R 11-12, M 13-14, TY 15 */
extern u16 *scrq, *scrq_end;    /* cells to draw */
extern long frame_t, frames, frame_cut, frame_len;
int mach_init(void);
void mach_reset(int cold);
void mach_frame(void);
void mach_pias(void);           /* everything that depends on the PIAs' registers */
int zpeek(u32 a); void zpoke(u32 a, int v);
void set_sp(u32 sp); u32 get_sp(void);
int getcc(void); void setcc(int v);
int io_read(u32 a, long t); void io_write(u32 a, int v, long t);
int rom_load(const char *dir); int rom_file(const char *path);
void type_text(const char *s);
void boot(void);                /* runs until BASIC waits for a key */

/* ---- files.c and tape.c ---- */
int file_open(const char *path); int file_save(const char *path); const char *file_error(int n);
int tape_open(u8 *p, long n); void tape_close(void); void tape_rewind(void);
int tape_bit(void); int tape_byte(void); void tape_leader(void); int tape_ear(long t); void tape_frame(long t);
extern u8 tape_in, tape_moving, tape_busy;
u8 *mload(const char *path, long *n);

/* ---- video.c, video.s ---- */
extern u8 *vbuf;                /* 320 x 200, 4 planes in ST low */
extern int vplanes; extern long vline;
extern u8 *vmem, *vtag;         /* what is shown, and its tags */
extern short vkind, vbpr, vrep, vrows;  /* 0 text, 1 two colours, 2 four, 3 and 4 the same with 16 bytes a line, 5 fine semigraphics; bytes a row, lines a row */
extern u8 vfull;                /* the pens are those of full screen: two colours need one plane only */
extern long tabl[256], tabr[256];       /* a byte as 8 pixels in 4 planes; for wide modes the left and the right 8 */
extern long tabt[256], sgtab[128][2];
extern u8 textg[128][12], vcss;
extern u16 vofs[768];
extern u8 vid_new;              /* the mode or the address has changed */
extern short vx0, vy0, vx1, vy1;        /* the area that was drawn, in pixels of the 256 x 192 */
extern u8 vborder;              /* 0 black, 1 green, 2 buff */
void video_init(void);
void video_pens(const u8 *pen, int full);       /* pen: 0 black, 1 text's paper and two colours' ink (full), 2-9 the eight colours */
void video_mode(void);          /* after vid_new */
int video_area(void); int video_draw(void); void scr_all(void);
void cells_text(u16 *from, u16 *to); void cells_fine(u16 *from, u16 *to); void cells_rows(u16 *from, u16 *to); void cells_one(u16 *from, u16 *to);
#endif
