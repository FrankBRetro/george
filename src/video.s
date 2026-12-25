; GEORGE: draws cells in ST low resolution, and marks them as seen
; Copyright (C) 2026 Francis C Bullen. GPL-2.0-or-later: see LICENSE
	section	text
	xdef	_cells_text,_cells_rows,_cells_one,_cells_fine
; void draw_...(u16 *from, u16 *to)
enter	macro
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	48(sp),a3
	move.l	52(sp),d7
	move.l	_vmem,a4
	move.l	_vtag,a5
	lea	_vofs,a6
	moveq	#1,d4
	endm
; the next cell: d5, and a1 its place in the picture
cell	macro
	move.w	(a3)+,d5
	move.w	d5,d0
	add.w	d0,d0
	moveq	#0,d1
	move.w	0(a6,d0.w),d1
	move.l	_vbuf,a1
	add.l	d1,a1
	endm
; d0: the offset of the cell's first byte in rows of 32
first	macro
	moveq	#31,d1
	and.w	d5,d1
	move.w	d5,d0
	sub.w	d1,d0
	lsl.w	#3,d0
	add.w	d1,d0
	endm

tline	macro
	moveq	#0,d0
	move.b	(a0)+,d0
	add.w	d0,d0
	add.w	d0,d0
	move.l	0(a2,d0.w),d1
	movep.l	d1,\1*160(a1)
	endm
_cells_text:
	enter
	lea	_tabt,a2
	bra	.more
.cell:	cell
	or.b	d4,0(a5,d5.w)
	moveq	#0,d0
	move.b	0(a4,d5.w),d0
	bmi	.sg
	add.w	d0,d0			; 12 lines each
	add.w	d0,d0
	move.w	d0,d1
	add.w	d0,d0
	add.w	d1,d0
	lea	_textg,a0
	add.w	d0,a0
	tline	0
	tline	1
	tline	2
	tline	3
	tline	4
	tline	5
	tline	6
	tline	7
	tline	8
	tline	9
	tline	10
	tline	11
.more:	cmp.l	a3,d7
	bne	.cell
	movem.l	(sp)+,d2-d7/a2-a6
	rts
.sg:	and.w	#127,d0
	lsl.w	#3,d0
	lea	_sgtab,a0
	movem.l	0(a0,d0.w),d0-d1
	movep.l	d0,0(a1)
	movep.l	d0,160(a1)
	movep.l	d0,320(a1)
	movep.l	d0,480(a1)
	movep.l	d0,640(a1)
	movep.l	d0,800(a1)
	movep.l	d1,960(a1)
	movep.l	d1,1120(a1)
	movep.l	d1,1280(a1)
	movep.l	d1,1440(a1)
	movep.l	d1,1600(a1)
	movep.l	d1,1760(a1)
	bra	.more

oline	macro
	or.b	d4,\1*32(a0)
	move.b	\1*32(a2),\1*160(a1)
	endm
_cells_one:
	enter
	bra	.more
.cell:	cell
	first
	lea	0(a5,d0.w),a0
	lea	0(a4,d0.w),a2
	oline	0
	oline	1
	oline	2
	oline	3
	oline	4
	oline	5
	oline	6
	oline	7
.more:	cmp.l	a3,d7
	bne	.cell
	movem.l	(sp)+,d2-d7/a2-a6
	rts

rline	macro
	or.b	d4,\1*32(a0)
	moveq	#0,d0
	move.b	\1*32(a4),d0
	add.w	d0,d0
	add.w	d0,d0
	move.l	0(a2,d0.w),d1
	movep.l	d1,\1*160(a1)
	endm
_cells_rows:
	enter
	lea	_tabl,a2
	cmp.w	#32,_vbpr
	bne	wide
	cmp.w	#1,_vrep
	bne	tall
	move.l	a4,d6
	bra	.more
.cell:	cell
	first
	lea	0(a5,d0.w),a0
	move.l	d6,a4
	add.w	d0,a4
	rline	0
	rline	1
	rline	2
	rline	3
	rline	4
	rline	5
	rline	6
	rline	7
.more:	cmp.l	a3,d7
	bne	.cell
out:	movem.l	(sp)+,d2-d7/a2-a6
	rts
; each row is several lines
tall:	bra.s	.more
.cell:	cell
	first
	moveq	#7,d3
.row:	or.b	d4,0(a5,d0.w)
	moveq	#0,d1
	move.b	0(a4,d0.w),d1
	add.w	d1,d1
	add.w	d1,d1
	move.l	0(a2,d1.w),d1
	move.w	_vrep,d2
	subq.w	#1,d2
.line:	movep.l	d1,0(a1)
	lea	160(a1),a1
	dbra	d2,.line
	add.w	#32,d0
	dbra	d3,.row
.more:	cmp.l	a3,d7
	bne.s	.cell
	bra	out
; 16 bytes a row, 16 pixels each
wide:	bra	.more
.cell:	cell
	moveq	#15,d1
	and.w	d5,d1
	move.w	d5,d0
	sub.w	d1,d0
	lsl.w	#3,d0
	add.w	d1,d0
	moveq	#7,d3
.row:	or.b	d4,0(a5,d0.w)
	moveq	#0,d1
	move.b	0(a4,d0.w),d1
	add.w	d1,d1
	add.w	d1,d1
	lea	_tabr,a0
	move.l	0(a0,d1.w),d6
	move.l	0(a2,d1.w),d1
	move.w	_vrep,d2
	subq.w	#1,d2
.line:	movep.l	d1,0(a1)
	movep.l	d6,1(a1)
	lea	160(a1),a1
	dbra	d2,.line
	add.w	#16,d0
	dbra	d3,.row
.more:	cmp.l	a3,d7
	bne	.cell
	bra	out

; text and blocks a few lines high: a byte a row, which may come from another cell than the row above
_cells_fine:
	enter
	bra	.more
.cell:	cell
	first
	move.w	d5,d6
	lsr.w	#5,d6
	mulu	_vrep,d6
	lsl.w	#3,d6
	divu	#12,d6
	swap	d6			; the line of its character
	moveq	#7,d3
.row:	or.b	d4,0(a5,d0.w)
	moveq	#0,d1
	move.b	0(a4,d0.w),d1
	move.w	_vrep,d2
	subq.w	#1,d2
	tst.b	d1
	bpl.s	.text
	and.w	#127,d1
	lsl.w	#3,d1
	cmp.w	#6,d6
	blo.s	.top
	addq.w	#4,d1
.top:	lea	_sgtab,a0
	move.l	0(a0,d1.w),d1
	add.w	_vrep,d6
.line:	movep.l	d1,0(a1)
	lea	160(a1),a1
	dbra	d2,.line
	bra.s	.next
.text:	add.w	d1,d1
	add.w	d1,d1
	move.w	d1,a0
	add.w	d1,d1
	add.w	a0,d1
	add.w	d6,d1
	lea	_textg,a2
	add.w	d1,a2
.tl:	moveq	#0,d1
	move.b	(a2)+,d1
	add.w	d1,d1
	add.w	d1,d1
	lea	_tabt,a0
	move.l	0(a0,d1.w),d1
	movep.l	d1,0(a1)
	lea	160(a1),a1
	addq.w	#1,d6
	dbra	d2,.tl
.next:	cmp.w	#12,d6
	blo.s	.in
	moveq	#0,d6
.in:	add.w	#32,d0
	dbra	d3,.row
.more:	cmp.l	a3,d7
	bne	.cell
	movem.l	(sp)+,d2-d7/a2-a6
	rts
