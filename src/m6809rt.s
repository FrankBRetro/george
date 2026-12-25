; GEORGE: what compiled 6809 code calls, and the way in and out.
; Copyright (C) 2026 Francis C Bullen. GPL-2.0-or-later: see LICENSE
; Registers: see jit.c. d0 d1 a0 a1 are free everywhere.
	section	text
	xdef	_run_cpu,_t_wtrap,_t_wtrap16,_t_rdio,_t_link,_t_relink,_t_vmiss,_t_disp,_t_dispi,_t_exitpc,_t_trap
	xdef	_t_ret,_t_miss,_t_setsp,_t_cop,_t_mulf,_t_rolv,_t_dac,_t_pshu,_t_pshs,_t_pul,_flush_cache

save	macro
	movem.l	d2-d7/a2-a4,_zr
	endm
load	macro
	movem.l	_zr,d2-d7/a2-a4
	endm

_run_cpu:
	movem.l	d2-d7/a2-a6,-(sp)
	move.l	sp,oldsp
	load
	move.l	_mbase,a5
	move.l	_tbase,a6
	move.w	_zpc,d0
	clr.w	_zexit
; ---- to the code for the address in d0, unless the time is up; t_dispi: or an interrupt can come in now
_t_dispi:
	move.b	_cchi,d1
	not.b	d1
	and.b	_irqline,d1
	beq.s	_t_disp
	tst.w	d7
	bmi	_t_exitpc
	and.l	#$ffff,d0
	save
	move.l	d0,-(sp)
	jsr	_take_int
	addq.l	#4,sp
	load
_t_disp:
	tst.w	d7
	bmi	_t_exitpc
disp:	move.w	d0,d1
	lsl.w	#3,d0
	and.w	#$7ff8,d0
	cmp.w	0(a3,d0.w),d1
	bne.s	_t_miss
	move.l	4(a3,d0.w),a0
	jmp	(a0)
_t_miss:				; d1: the address
	save
	moveq	#0,d0
	move.w	d1,d0
	move.w	d0,_zpc
	move.l	d0,-(sp)
	jsr	_jit_lookup
	addq.l	#4,sp
go:	move.l	d0,a0
	load
	jmp	(a0)

; ---- RTS. The condition codes are those of the time left
_t_ret:
	bmi.s	.out
	move.b	(a4)+,-(sp)
	move.b	(a4)+,1(sp)
	move.w	(sp)+,d0
	move.w	d0,d1
	lsl.w	#3,d0
	and.w	#$7ff8,d0
	cmp.w	0(a3,d0.w),d1
	bne.s	_t_miss
	move.l	4(a3,d0.w),a0
	jmp	(a0)
.out:	move.b	(a4)+,-(sp)
	move.b	(a4)+,1(sp)
	move.w	(sp)+,d0
	bra.s	_t_exitpc

; ---- out: d0 is the 6809's address
_t_trap:
	move.w	#2,_zexit
_t_exitpc:
	move.w	d0,_zpc
	save
	move.l	oldsp,sp
	movem.l	(sp)+,d2-d7/a2-a6
	rts

; ---- an exit without its block, a block that is gone, a comparison that failed
_t_link:
	move.l	(sp)+,a0
	save
	move.l	a0,-(sp)
	jsr	_jit_link
	addq.l	#4,sp
	bra	go
_t_relink:
	move.l	(sp)+,a0
	save
	move.l	a0,-(sp)
	jsr	_jit_relink
	addq.l	#4,sp
	bra	go
_t_vmiss:
	move.l	(sp)+,a0
	save
	move.l	a0,-(sp)
	jsr	_jit_vmiss
	addq.l	#4,sp
	bra	go

; ---- a write that needs a look: d0 address, d1 byte (or word). After the call: the next address, cycles so far.
; Comes back 4 bytes further, or not at all if compiled code was changed or an interrupt can come.
_t_wtrap:
	move.l	(sp),a0
	move.w	2(a0),_wacc
	bsr	wbyte
	tst.b	_codehit
	bne.s	stopb
	move.l	(sp)+,a0
	jmp	4(a0)
_t_wtrap16:
	move.l	(sp),a0
	move.w	2(a0),_wacc
	move.w	d1,-(sp)
	lsr.w	#8,d1
	bsr	wbyte
	move.w	(sp)+,d1
	addq.w	#1,d0
	bsr.s	wbyte
	tst.b	_codehit
	bne.s	stopw
	move.l	(sp)+,a0
	jmp	4(a0)
stopb:	ext.w	d1
stopw:	move.l	(sp),a0			; the block is left before it makes the flags of this store
	btst	#7,2(a0)
	beq.s	stop
	and.b	#1,d6
	btst	#6,2(a0)
	beq.s	.st
	moveq	#0,d6
.st:	tst.w	d1
	bne.s	.nz
	addq.b	#4,d6
.nz:	bpl.s	stop
	addq.b	#8,d6
stop:	clr.b	_codehit		; the block may be the one that was changed: leave it
	move.l	(sp)+,a0
	move.w	(a0)+,d0
	move.w	(a0),d1
	and.w	#$3fff,d1
	sub.w	d1,d7
	bra	_t_dispi
; writes a byte whatever is there. Keeps d0 and d1, uses a0 and a1
wbyte:	move.l	d2,-(sp)
	lea	0(a6,d0.w),a0
	move.b	(a0),d2
	bne.s	.what
.plain:	move.b	d1,0(a5,d0.w)
.none:	move.l	(sp)+,d2
	rts
.what:	btst	#1,d2
	bne.s	.none			; the ROM
	btst	#2,d2
	bne.s	.io
	move.b	d1,0(a5,d0.w)
	btst	#0,d2
	beq.s	.code
	bsr	mark
	tst.b	(a0)			; mark leaves a0
	bpl.s	.none
.code:	st	_codehit		; compiled code
	movem.l	d0-d1,-(sp)
	and.l	#$ffff,d0
	move.l	d0,-(sp)
	jsr	_code_write
	addq.l	#4,sp
	movem.l	(sp)+,d0-d1
	bra.s	.none
.io:	cmp.w	#$ff02,d0		; the keyboard's columns: many times a frame
	bne	.cio
	btst	#2,_pia_c+1
	beq	.cio
	cmp.b	#$ff,_pia_dir+1
	bne	.cio
	tst.b	_pia_dir
	bne	.cio
	move.b	d1,_pia_d+1
	move.b	d1,$ff02-$10000(a5)
	move.b	_fire,d2
	tst.b	_keydown
	beq.s	.nokey
	move.w	d1,-(sp)
	lea	_keys,a0
	lsr.b	#1,d1
	bcs.s	.k0
	or.b	0(a0),d2
.k0:	lsr.b	#1,d1
	bcs.s	.k1
	or.b	1(a0),d2
.k1:	lsr.b	#1,d1
	bcs.s	.k2
	or.b	2(a0),d2
.k2:	lsr.b	#1,d1
	bcs.s	.k3
	or.b	3(a0),d2
.k3:	lsr.b	#1,d1
	bcs.s	.k4
	or.b	4(a0),d2
.k4:	lsr.b	#1,d1
	bcs.s	.k5
	or.b	5(a0),d2
.k5:	lsr.b	#1,d1
	bcs.s	.k6
	or.b	6(a0),d2
.k6:	lsr.b	#1,d1
	bcs.s	.k7
	or.b	7(a0),d2
.k7:
	move.w	(sp)+,d1
.nokey:	or.b	#$80,d2
	not.b	d2
	lea	$ff00-$10000(a5),a0
	and.b	#$80,(a0)
	or.b	d2,(a0)
	move.l	(sp)+,d2
	rts
.cio:	move.w	d0,d2			; writes that change nothing are frequent, too
	and.w	#$fffd,d2
	cmp.w	#$ff01,d2
	bne.s	.not1
	lea	_pia_c,a0
	btst	#1,d0
	beq.s	.same
	addq.l	#1,a0
.same:	move.b	(a0),d2
	eor.b	d1,d2
	and.b	#$3f,d2
	bne.s	.cio2
	move.l	(sp)+,d2
	rts
.not1:	cmp.w	#$ff00,d0
	bne.s	.cio2
	btst	#2,_pia_c
	beq.s	.cio2
	tst.b	_pia_dir
	bne.s	.cio2
	move.b	d1,_pia_d
	move.l	(sp)+,d2
	rts
.cio2:	move.l	(sp)+,d2
	save
	movem.l	d0-d1,-(sp)
	ext.l	d7
	moveq	#0,d2
	move.w	_wacc,d2
	and.w	#$3fff,d2
	sub.l	d7,d2
	add.l	_slice_end,d2
	move.l	d2,-(sp)
	and.l	#$ff,d1
	move.l	d1,-(sp)
	and.l	#$ffff,d0
	move.l	d0,-(sp)
	jsr	_io_write
	lea	12(sp),sp
	movem.l	(sp)+,d0-d1
	load
	rts

; the screen: a0 the byte's tag. Queues the cell and lets its other bytes be written freely.
; Text: a cell is a byte. Else 8 rows of vbpr bytes: cell = (offset / 8, without the column) + column
mark:	movem.l	d0-d1/a0-a1,-(sp)
	move.l	a0,d0
	sub.l	_vtag,d0		; the offset in the picture
	move.l	_scrq_end,a1
	tst.w	_vkind
	bne.s	.rows
	move.w	d0,(a1)+
	move.l	a1,_scrq_end
	and.b	#$fe,(a0)
	movem.l	(sp)+,d0-d1/a0-a1
	rts
.rows:	cmp.w	#16,_vbpr
	beq.s	.wide
	moveq	#31,d1
	and.w	d0,d1			; the column
	and.w	#$1f00,d0		; the group of 8 rows
	add.w	d1,d0
	move.l	_vtag,a0
	lea	0(a0,d0.w),a0		; its first byte in this column
	sub.w	d1,d0
	lsr.w	#3,d0
	bra.s	.put
.wide:	moveq	#15,d1
	and.w	d0,d1
	and.w	#$1f80,d0
	add.w	d1,d0
	move.l	_vtag,a0
	lea	0(a0,d0.w),a0
	sub.w	d1,d0
	lsr.w	#3,d0
.put:	add.w	d1,d0
	move.w	d0,(a1)+
	move.l	a1,_scrq_end
	moveq	#-2,d0
	move.w	_vbpr,d1
	and.b	d0,(a0)
	add.w	d1,a0
	and.b	d0,(a0)
	add.w	d1,a0
	and.b	d0,(a0)
	add.w	d1,a0
	and.b	d0,(a0)
	add.w	d1,a0
	and.b	d0,(a0)
	add.w	d1,a0
	and.b	d0,(a0)
	add.w	d1,a0
	and.b	d0,(a0)
	add.w	d1,a0
	and.b	d0,(a0)
	movem.l	(sp)+,d0-d1/a0-a1
	rts

; ---- reading a port, or any address: d0. After the call: cycles so far. The byte comes back in d0
_t_rdio:
	cmp.w	#$ff00,d0
	bhs.s	.io
.mem:	move.b	0(a5,d0.w),d0
	move.l	(sp)+,a0
	jmp	2(a0)
.io:	cmp.w	#$ff40,d0
	bhs.s	.mem
	cmp.w	#$ff00,d0
	beq.s	.mem
	cmp.w	#$ff02,d0
	bne.s	.cio
	btst	#2,_pia_c+1
	beq.s	.cio
	move.b	_pia_c+1,d1
	and.b	#$c0,d1
	beq.s	.mem
.cio:
	save
	move.l	(sp)+,a0
	moveq	#0,d1
	move.w	(a0)+,d1
	move.l	a0,-(sp)
	ext.l	d7
	sub.l	d7,d1
	add.l	_slice_end,d1
	move.l	d1,-(sp)
	and.l	#$ffff,d0
	move.l	d0,-(sp)
	jsr	_io_read
	addq.l	#8,sp
	load
	rts
; STA $FF20, d1: the sound converter, which is also half of the joysticks'
_t_dac:	move.b	_pia_d+2,d0
	eor.b	d1,d0
	move.b	d1,_pia_d+2
	and.b	_pia_dir+2,d0
	beq.s	.done
	move.b	d1,d0
	and.b	_pia_dir+2,d0
	bclr	#0,d0
	or.b	#1,d0
	move.b	d0,$ff20-$10000(a5)	; what is read there: the tape is quiet
	and.b	#$fc,d0			; is the joystick above it? That is bit 7 of FF00
	cmp.b	_joycmp,d0
	bhi.s	.low
	bset	#7,$ff00-$10000(a5)
	bra.s	.snd
.low:	bclr	#7,$ff00-$10000(a5)
.snd:	tst.b	_dac_on
	beq.s	.done
	move.w	_sndn,d1
	cmp.w	#1020,d1
	bhs.s	.done
	lea	_sndv,a0
	addq.w	#1,_sndn
	move.b	d0,0(a0,d1.w)
	add.w	d1,d1
	lea	_sndt,a0
	lea	0(a0,d1.w),a1
	move.l	(sp),a0
	moveq	#0,d0
	move.w	(a0),d0
	sub.w	d7,d0
	add.w	_slice_end+2,d0
	move.w	d0,(a1)
.done:	move.l	(sp)+,a0
	jmp	2(a0)

; ---- the stack
_t_setsp:				; S = d0. The place is the one after S-1, so that 0x8000 is the end of 0x7FFF
	moveq	#0,d1			; after the call: the next address, cycles so far, as for a write
	move.w	d0,d1
	subq.w	#1,d0
	lea	0(a5,d0.w),a4
	addq.l	#1,a4
	move.l	a4,a0
	sub.l	d1,a0
	move.l	a0,_spbase
	cmp.b	#2,_opt_stack
	beq.s	.ok
	lea	0(a6,d0.w),a0
	moveq	#-128,d1
	and.b	(a0),d1			; into compiled code, or into the screen? Then pushes are watched from now on
	bne.s	.code
	btst	#0,(a0)
	beq.s	.ok
	tst.b	_opt_stack
	bne.s	.ok
	move.b	#1,_opt_stack
	bra.s	.flush
.code:	move.b	#2,_opt_stack
.flush:	save
	jsr	_jit_flush
	load
	bra	stop
.ok:	move.l	(sp)+,a0
	jmp	4(a0)
; PSHS where the stack may lie in the screen or in code. After the call: which registers, the next address, cycles so far
_t_pshs:
	move.l	(sp),a0
	move.w	(a0)+,d1
	moveq	#0,d0
	lea	sizes,a1
	move.b	0(a1,d1.w),d0
	move.l	a4,a1
	sub.l	a5,a1
	add.l	a6,a1
	neg.w	d0
	lea	0(a1,d0.w),a1		; the tags there
	neg.w	d0
	subq.w	#1,d0
	moveq	#0,d1
.tag:	or.b	(a1)+,d1
	dbra	d0,.tag
	tst.b	d1
	bne	.slow
	move.b	-1(a0),d0
	bpl.s	.p0
	move.b	1(a0),-(a4)
	move.b	(a0),-(a4)
.p0:	btst	#6,d0
	beq.s	.p1
	move.b	d5,-(a4)
	move.w	d5,-(sp)
	move.b	(sp)+,-(a4)
.p1:	btst	#5,d0
	beq.s	.p2
	move.w	a2,d1
	move.b	d1,-(a4)
	lsr.w	#8,d1
	move.b	d1,-(a4)
.p2:	btst	#4,d0
	beq.s	.p3
	move.b	d4,-(a4)
	move.w	d4,-(sp)
	move.b	(sp)+,-(a4)
.p3:	btst	#3,d0
	beq.s	.p3b
	move.b	_zdpw,-(a4)
.p3b:	btst	#2,d0
	beq.s	.p4
	move.b	d3,-(a4)
.p4:	btst	#1,d0
	beq.s	.p5
	move.b	d2,-(a4)
.p5:	btst	#0,d0
	beq.s	.p6
	moveq	#15,d1			; not the 68000's X
	and.b	d6,d1
	or.b	_cchi,d1
	move.b	d1,-(a4)
.p6:	move.l	(sp)+,a0
	jmp	6(a0)
.slow:	move.l	a4,d1
	sub.l	_spbase,d1
	move.w	d5,d0
	bsr	many
	sub.l	d0,a4
	bra	pushed
; PSHU: after the call: which registers, the next address, cycles so far. Often a fast way to fill the screen
_t_pshu:
	move.l	(sp),a0
	move.w	(a0)+,d1
	moveq	#0,d0
	lea	sizes,a1
	move.b	0(a1,d1.w),d0
	neg.w	d0
	add.w	d5,d0
	lea	0(a6,d0.w),a1		; the tags there
	neg.w	d0
	add.w	d5,d0
	subq.w	#1,d0
	bmi	.none
	moveq	#0,d1
.tag:	or.b	(a1)+,d1
	dbra	d0,.tag
	tst.b	d1
	bne	.slow
	move.b	-1(a0),d0
	lea	0(a5,d5.w),a1
	bpl.s	.p0
	move.b	1(a0),-(a1)
	move.b	(a0),-(a1)
	subq.w	#2,d5
.p0:	btst	#6,d0
	beq.s	.p1
	move.l	a4,d1			; S
	sub.l	_spbase,d1
	move.b	d1,-(a1)
	lsr.w	#8,d1
	move.b	d1,-(a1)
	subq.w	#2,d5
.p1:	btst	#5,d0
	beq.s	.p2
	move.w	a2,d1
	move.b	d1,-(a1)
	lsr.w	#8,d1
	move.b	d1,-(a1)
	subq.w	#2,d5
.p2:	btst	#4,d0
	beq.s	.p3
	move.b	d4,-(a1)
	move.w	d4,-(sp)
	move.b	(sp)+,-(a1)
	subq.w	#2,d5
.p3:	btst	#3,d0
	beq.s	.p3b
	move.b	_zdpw,-(a1)
	subq.w	#1,d5
.p3b:	btst	#2,d0
	beq.s	.p4
	move.b	d3,-(a1)
	subq.w	#1,d5
.p4:	btst	#1,d0
	beq.s	.p5
	move.b	d2,-(a1)
	subq.w	#1,d5
.p5:	btst	#0,d0
	beq.s	.p6
	moveq	#15,d1			; not the 68000's X
	and.b	d6,d1
	or.b	_cchi,d1
	move.b	d1,-(a1)
	subq.w	#1,d5
.p6:
.none:	move.l	(sp)+,a0
	jmp	6(a0)
.slow:	move.w	d5,d1
	move.l	a4,d0
	sub.l	_spbase,d0
	bsr.s	many
	sub.w	d0,d5
; a block may have been hit
pushed:	move.l	(sp)+,a0
	tst.b	_codehit
	bne.s	.hit
	jmp	6(a0)
.hit:	addq.l	#2,a0
	move.l	a0,-(sp)
	bra	stop
; a push byte by byte, past the tags. (sp): this return, then the call's: a0 like that. d1 the pointer, d0 the other one (U or S)
; Returns how many in d0
many:	movem.l	d2-d3,-(sp)
	move.l	12(sp),a0
	move.w	4(a0),_wacc
	move.w	(a0),d3
	lea	pbuf,a1			; the bytes, the first one first
	tst.b	d3
	bpl.s	.m0
	move.b	3(a0),(a1)+
	move.b	2(a0),(a1)+
.m0:	btst	#6,d3
	beq.s	.m1
	move.b	d0,(a1)+
	move.w	d0,-(sp)
	move.b	(sp)+,(a1)+
.m1:	btst	#5,d3
	beq.s	.m2
	move.w	a2,d0
	move.b	d0,(a1)+
	lsr.w	#8,d0
	move.b	d0,(a1)+
.m2:	btst	#4,d3
	beq.s	.m3
	move.b	d4,(a1)+
	move.w	d4,-(sp)
	move.b	(sp)+,(a1)+
.m3:	btst	#3,d3
	beq.s	.m4
	move.b	_zdpw,(a1)+
.m4:	btst	#2,d3
	beq.s	.m5
	move.b	7(sp),(a1)+		; B, kept as d3
.m5:	btst	#1,d3
	beq.s	.m6
	move.b	3(sp),(a1)+		; A
.m6:	btst	#0,d3
	beq.s	.m7
	moveq	#15,d0			; not the 68000's X
	and.b	d6,d0
	or.b	_cchi,d0
	move.b	d0,(a1)+
.m7:	movem.l	(sp)+,d2-d3		; as compiled code has them, for the ports
	move.w	d1,d0
	move.l	#pbuf,pnext
	lea	sizes,a0
	move.l	4(sp),a1
	move.w	(a1),d1
	move.b	0(a0,d1.w),pleft
	beq.s	.zero
.byte:	subq.w	#1,d0
	move.l	pnext,a0
	move.b	(a0)+,d1
	move.l	a0,pnext
	bsr	wbyte
	subq.b	#1,pleft
	bne.s	.byte
.zero:	move.l	4(sp),a1
	move.w	(a1),d1
	lea	sizes,a0
	moveq	#0,d0
	move.b	0(a0,d1.w),d0
	rts

; ---- PULS and PULU with CC or DP: the block ends here. After the call: 35 or 37, which registers, the next address, cycles so far
_t_pul:	move.l	(sp)+,a1
	move.l	a4,a0
	cmp.w	#$35,(a1)+
	beq.s	.go
	lea	0(a5,d5.w),a0
.go:	move.w	(a1)+,d0
	move.w	(a1)+,-(sp)		; where it goes on
	sub.w	(a1),d7
	btst	#0,d0
	beq.s	.1
	move.b	(a0)+,d1
	move.b	d1,d6
	and.w	#15,d6
	and.b	#$f0,d1
	move.b	d1,_cchi
.1:	btst	#1,d0
	beq.s	.2
	move.b	(a0)+,d2
.2:	btst	#2,d0
	beq.s	.3
	move.b	(a0)+,d3
.3:	btst	#3,d0
	beq.s	.4
	move.b	(a0)+,d1
	cmp.b	_zdpw,d1
	beq.s	.4
	move.b	d1,_zdpw
	tst.b	_dp_moves
	bne.s	.4
	or.w	#$8000,d0		; it needs another table
.4:	btst	#4,d0
	beq.s	.5
	move.b	(a0)+,-(sp)
	move.b	(a0)+,1(sp)
	move.w	(sp)+,d4
.5:	btst	#5,d0
	beq.s	.6
	move.b	(a0)+,-(sp)
	move.b	(a0)+,1(sp)
	move.w	(sp)+,a2
.6:	cmp.w	#$35,-6(a1)
	bne.s	.u
	btst	#6,d0
	beq.s	.7
	move.b	(a0)+,-(sp)
	move.b	(a0)+,1(sp)
	move.w	(sp)+,d5
.7:	tst.b	d0
	bpl.s	.8
	move.b	(a0)+,(sp)
	move.b	(a0)+,1(sp)
.8:	move.l	a0,a4
	bra.s	.done
.u:	tst.b	d0
	bpl.s	.9
	move.b	(a0)+,(sp)
	move.b	(a0)+,1(sp)
.9:	sub.l	a5,a0
	move.w	a0,d5
.done:	tst.w	d0
	bpl.s	.same
	save
	moveq	#0,d1
	move.b	_zdpw,d1
	move.l	d1,-(sp)
	jsr	_set_dp
	addq.l	#4,sp
	load
.same:	move.w	(sp)+,d0
	bra	_t_dispi

; how many bytes PSHS writes
sizes:
	dc.b	0,1,1,2,1,2,2,3,1,2,2,3,2,3,3,4
	dc.b	2,3,3,4,3,4,4,5,3,4,4,5,4,5,5,6
	dc.b	2,3,3,4,3,4,4,5,3,4,4,5,4,5,5,6
	dc.b	4,5,5,6,5,6,6,7,5,6,6,7,6,7,7,8
	dc.b	2,3,3,4,3,4,4,5,3,4,4,5,4,5,5,6
	dc.b	4,5,5,6,5,6,6,7,5,6,6,7,6,7,7,8
	dc.b	4,5,5,6,5,6,6,7,5,6,6,7,6,7,7,8
	dc.b	6,7,7,8,7,8,8,9,7,8,8,9,8,9,9,10
	dc.b	2,3,3,4,3,4,4,5,3,4,4,5,4,5,5,6
	dc.b	4,5,5,6,5,6,6,7,5,6,6,7,6,7,7,8
	dc.b	4,5,5,6,5,6,6,7,5,6,6,7,6,7,7,8
	dc.b	6,7,7,8,7,8,8,9,7,8,8,9,8,9,9,10
	dc.b	4,5,5,6,5,6,6,7,5,6,6,7,6,7,7,8
	dc.b	6,7,7,8,7,8,8,9,7,8,8,9,8,9,9,10
	dc.b	6,7,7,8,7,8,8,9,7,8,8,9,8,9,9,10
	dc.b	8,9,9,10,9,10,10,11,9,10,10,11,10,11,11,12
; ---- the rare instructions, in C. After the call: which, its operand byte, next address, cycles so far
_t_cop:	move.l	(sp)+,a0
	move.w	(a0)+,d0
	move.w	(a0)+,d1
	move.l	a0,-(sp)
	move.w	d1,-(sp)
	move.w	d0,-(sp)
cop2:	save				; (sp): op, operand; then the address of the other two words
	moveq	#0,d0
	move.w	(sp)+,d0
	moveq	#0,d1
	move.w	(sp)+,d1
	move.l	(sp),a0
	moveq	#0,d2
	move.w	2(a0),d2
	move.l	d2,-(sp)
	move.w	(a0),d2
	move.l	d2,-(sp)
	move.l	d1,-(sp)
	move.l	d0,-(sp)
	jsr	_c_op
	lea	16(sp),sp
	load
	tst.l	d0
	bne.s	.away
	move.l	(sp)+,a0
	jmp	4(a0)
.away:	addq.l	#4,sp
	clr.b	_codehit
	move.w	_zpc,d0
	bra	_t_dispi
; MUL: Z and C (bit 7 of B) from the product in d0; N and V stay
_t_mulf:
	and.b	#$a,d6
	tst.w	d0
	bne.s	.1
	addq.b	#4,d6
.1:	tst.b	d0
	bpl.s	.2
	addq.b	#1,d6
.2:	rts
; ROL: V = N eor C, in d6; keeps d1
_t_rolv:
	and.b	#$d,d6
	move.b	d6,d0
	lsr.b	#3,d0
	eor.b	d6,d0
	and.b	#1,d0
	add.b	d0,d0
	or.b	d0,d6
	rts

; ---- after code was written: nothing on a 68000, the instruction cache on a 68020 and up
_flush_cache:
	tst.w	_cpu_type
	beq.s	.no
	move.l	d2,-(sp)
	move.l	a2,-(sp)
	pea	flushit(pc)
	move.w	#38,-(sp)
	trap	#14
	addq.l	#6,sp
	move.l	(sp)+,a2
	move.l	(sp)+,d2
.no:	rts
flushit:
	cmp.w	#40,_cpu_type
	bhs.s	.40
	dc.w	$4e7a,$0002		; movec cacr,d0
	or.w	#$0808,d0		; clear both caches
	dc.w	$4e7b,$0002
	rts
.40:	dc.w	$f4f8			; cpusha bc
	rts

	section	data
	xdef	_op_movesr
_op_movesr:
	dc.w	$40c0

	section	bss
	xdef	_zr,_zpc,_zexit,_cchi,_zdpw,_irqline,_waiting,_spbase,_mbase,_tbase,_slice_end,_codehit,_dac_on,_joycmp,_wacc
	xdef	_sndn,_sndt,_sndv,_pia_d,_pia_dir,_pia_c,_keys,_cpu_type,_hw_border,_hw_pal
_zr:	ds.l	9
_spbase:	ds.l	1
_mbase:	ds.l	1
_tbase:	ds.l	1
_slice_end:	ds.l	1
oldsp:	ds.l	1
pnext:	ds.l	1
pbuf:	ds.b	12
_zpc:	ds.w	1
_zexit:	ds.w	1
_wacc:	ds.w	1
_zdpw:	ds.w	1
_cpu_type:	ds.w	1
_sndn:	ds.w	1
_sndt:	ds.w	1024
_sndv:	ds.b	1024
_hw_pal:	ds.w	16
_pia_d:	ds.b	4
_pia_dir:	ds.b	4
_pia_c:	ds.b	4
_keys:	ds.b	8
_cchi:	ds.b	1
_irqline:	ds.b	1
_waiting:	ds.b	1
_codehit:	ds.b	1
pleft:	ds.b	1
_dac_on:	ds.b	1
_joycmp:	ds.b	1
_hw_border:	ds.b	1
