/* A plain 6809 interpreter to compare with. Copyright (C) 2026 Francis C Bullen. GPL-2.0-or-later */
#include <stdint.h>
typedef struct { uint8_t a, b, cc, dp; uint16_t x, y, u, s, pc; long t; int wait; } M6809;
extern M6809 z;
int  rdb(int a); void wrb(int a, int v);        /* the host's memory and ports */
extern int irq;                                 /* waiting: F 40, I 10 */
void zstep(void);
