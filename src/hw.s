; GEORGE: keyboard, clock, sound chip and screen registers, and a few XBIOS calls
; Copyright (C) 2026 Francis C Bullen. GPL-2.0-or-later: see LICENSE
	section	text
	xdef	_VgetMonitor
	xdef	_sprint_joy
	xdef	_nap,_Psignal,_Pterm
	xdef	_Kbdvbase,_VsetMode,_VsetScreen,_ticks,_kbd_hook,_kbd_old,_ikbd_irq,_ym_out
_Kbdvbase:
	movem.l	d2/a2,-(sp)
	move.w	#34,-(sp)
	trap	#14
	addq.l	#2,sp
	movem.l	(sp)+,d2/a2
	rts
_VgetMonitor:				; Falcon: 0 black and white, 1 RGB, 2 VGA, 3 television
	movem.l	d2/a2,-(sp)
	move.w	#89,-(sp)
	trap	#14
	addq.l	#2,sp
	movem.l	(sp)+,d2/a2
	rts
_VsetMode:				; (mode); Falcon
	movem.l	d2/a2,-(sp)
	move.w	14(sp),-(sp)
	move.w	#88,-(sp)
	trap	#14
	addq.l	#4,sp
	movem.l	(sp)+,d2/a2
	rts
_VsetScreen:				; (logical, physical, mode); Falcon
	movem.l	d2/a2,-(sp)
	move.w	22(sp),-(sp)
	move.w	#3,-(sp)
	move.l	20(sp),-(sp)
	move.l	20(sp),-(sp)
	move.w	#5,-(sp)
	trap	#14
	lea	14(sp),sp
	movem.l	(sp)+,d2/a2
	rts
_sprint_joy:				; the joysticks, for a program in a window: SpriNT's own GEMDOS call. Bits 0-7: port 1
	movem.l	d2/a2,-(sp)
	move.w	#$1f7,-(sp)
	trap	#1
	addq.l	#2,sp
	movem.l	(sp)+,d2/a2
	rts
_nap:	movem.l	d2/a2,-(sp)		; Fselect(5, 0, 0, 0): MiNT and SpriNT
	clr.l	-(sp)
	clr.l	-(sp)
	clr.l	-(sp)
	move.w	#5,-(sp)
	move.w	#$11d,-(sp)
	trap	#1
	lea	16(sp),sp
	movem.l	(sp)+,d2/a2
	rts
_Pterm:	move.w	6(sp),-(sp)
	move.w	#$4c,-(sp)
	trap	#1
_Psignal:				; (signal, function): MiNT and SpriNT
	movem.l	d2/a2,-(sp)
	move.l	16(sp),-(sp)
	move.w	18(sp),-(sp)
	move.w	#$112,-(sp)
	trap	#1
	addq.l	#8,sp
	movem.l	(sp)+,d2/a2
	rts
_ticks:	move.l	$4ba.w,d0		; 200 a second. With Supexec, or in supervisor mode
	rts
_ym_out:				; (register, value), in supervisor mode
	move.l	4(sp),d0
	move.l	8(sp),d1
	move.w	sr,-(sp)
	or.w	#$700,sr
	move.b	d0,$ffff8800.w
	move.b	d1,$ffff8802.w
	move.w	(sp)+,sr
	rts

; ---- in a window: a look at each key as it passes by. TOS 2 and later, MiNT, MagiC: the vector before KBDVBASE.
	dc.b	"XBRA","GRGE"
_kbd_old:
	dc.l	0
_kbd_hook:				; d0.b: the scan code, with bit 7 if released
	movem.l	d0/a0,-(sp)
	st	_hook_alive
	tst.b	_kbd_on
	beq.s	.on
	move.w	d0,-(sp)
	and.w	#$7f,d0
	lea	_down,a0
	lea	0(a0,d0.w),a0
	move.w	(sp)+,d0
	tst.b	d0
	smi	(a0)
	not.b	(a0)			; $FF: pressed
	st	_keys_new
.on:	movem.l	(sp)+,d0/a0
	move.l	_kbd_old(pc),-(sp)
	rts

; ---- full screen: the keyboard's interrupt is ours, so keys and the joystick cost nothing else
_ikbd_irq:
	movem.l	d0/a0,-(sp)
.next:	btst	#7,$fffffc00.w
	beq	.midi
	move.b	$fffffc02.w,d0
	tst.b	packet
	bne	.in
	cmp.b	#$61,d0			; the keys that leave are remembered, however short: 1 Undo
	bne.s	.no1
	move.b	#1,_leave_full
.no1:	cmp.b	#$44,d0			; 2 F10
	bne.s	.no2
	move.b	#2,_leave_full
.no2:	cmp.b	#$43,d0			; 3 F9
	bne.s	.no3
	move.b	#3,_leave_full
.no3:	cmp.b	#1,d0			; 4 Control-Alternate-Esc: Esc alone is the emulated machine's
	bne.s	.stay
	tst.b	_down+$1d
	beq.s	.stay
	tst.b	_down+$38
	beq.s	.stay
	move.b	#4,_leave_full
.stay:	cmp.b	#$f6,d0
	bhs.s	.head
	move.w	d0,-(sp)
	and.w	#$7f,d0
	lea	_down,a0
	lea	0(a0,d0.w),a0
	move.w	(sp)+,d0
	tst.b	d0
	smi	(a0)
	not.b	(a0)
	st	_keys_new
	bra	.midi
.head:	move.b	d0,kind			; what follows: so many bytes
	moveq	#0,d0
	move.b	kind,d0
	lea	packs(pc),a0
	sub.w	#$f6,d0
	move.b	0(a0,d0.w),packet
	bra	.midi
.in:	subq.b	#1,packet
	cmp.b	#$ff,kind		; joystick 1
	bne	.midi
	move.b	d0,_joybits
	st	_keys_new
.midi:	btst	#7,$fffffc04.w
	beq.s	.done
	move.b	$fffffc06.w,d0
.done:	btst	#4,$fffffa01.w		; more to come?
	beq	.next
	move.b	#$bf,$fffffa11.w
	movem.l	(sp)+,d0/a0
	rte
packs:	dc.b	7,5,2,2,2,2,6,2,1,1

	section	bss
	xdef	_leave_full
	xdef	_down,_kbd_on,_keys_new,_joybits,_hook_alive
_down:	ds.b	128
packet:	ds.b	1
kind:	ds.b	1
_kbd_on:	ds.b	1
_leave_full:	ds.b	1
_keys_new:	ds.b	1
_joybits:	ds.b	1
_hook_alive:	ds.b	1
