/* GEORGE: what main.c, full.c and sound.c share
   Copyright (C) 2026 Francis C Bullen. GPL-2.0-or-later: see LICENSE */
#ifndef APP_H
#define APP_H
extern u8 down[128], kbd_on, keys_new, joybits, hook_alive;     /* hw.s */
extern void *kbd_old;
void kbd_hook(void); void ikbd_irq(void); long ticks(void); void ym_out(int r, int v);
void *Kbdvbase(void); long VsetMode(int m); long VgetMonitor(void); long VsetScreen(void *l, void *p, int mode);
extern int video_kind;          /* _VDO: 0 ST, 1 STE, 2 TT, 3 Falcon */
extern int has_dma;             /* sound DMA */
extern u8 opt_true, opt_limit, opt_pause, opt_sound, opt_joy, opt_arrows, opt_steady, in_full;
extern int speed;               /* percent, of the last second or so */
void keys_update(void);
long now(void);                 /* 200 a second */
int run_frame(void);            /* one frame, with its sound; 1: it is time to draw */
long ahead(void);               /* how many ticks there are to spare */
void pace_start(void);
extern int is_sprint;           /* the kernel is SpriNT: full screen is in a workspace of its own, and others run meanwhile */
extern u8 leave_full;           /* the key that left full screen, however short it was pressed; 0: none */
enum { LEFT_UNDO = 1, LEFT_BEHIND, LEFT_ASLEEP, LEFT_END };     /* Undo; F10: it runs on, also in the background; F9: it sleeps; Control-Alternate-Esc: the program ends */
void nap(void);                 /* 5 ms for the other programs (Fselect) */
long Psignal(int sig, void *f); void Pterm(int code); long sprint_joy(void); int sprint_full(void); void sprint_back(void);
void sound_frame(void); void sound_off(void); void sound_init(void);
void border_fill(int pen);
void tape_again(void);          /* files.c: everything anew, and the tape from its start */
void cart_out(void);
int full_run(void);             /* 0: back to GEM; -1: this monitor cannot do it */
#endif
