| softrom.s - runs a ROM image from RAM in place of the card's own ROM.
| SPDX-License-Identifier: GPL-3.0-or-later
|
| ALFLoad copies soft..soft_end to chip RAM, fills in the addresses marked *,
| hooks it into exec's KickMemPtr and KickTagPtr and restarts the Amiga. It then
| survives resets, but not power-off. Two residents run at each start:
|   106, after expansion.library has configured the boards (110) and before it
|        runs their ROMs (105): marks the card's ROM as "no DiagArea", so the
|        card's own driver doesn't start;
|   0,   where the card's driver would start: gives the card our DiagArea,
|        runs its DiagPoint and starts the driver.
| Code here is position-independent.

	.text
	.globl	_soft, _soft_end
_soft:
	.long	0, 0			|  0 MemList: node
	.byte	0, 0
	.long	0
	.short	1			| 14 ml_NumEntries
	.long	0, 0			| 16 *address, *length
	.long	0, 0, 0			| 24 *the two tags, *the next list or 0
tag1:					| 36
	.short	0x4AFC
	.long	0, 0			| *tag1, *end
	.byte	1, 1, 0, 106
	.long	0, 0, 0			| *name, *name, *init1
tag2:					| 62
	.short	0x4AFC
	.long	0, 0
	.byte	1, 1, 0, 0
	.long	0, 0, 0			| *name, *name, *init2
	.long	init1-_soft		| 88 offsets for ALFLoad
	.long	init2-_soft
	.long	name-_soft
step:	.long	0			| 100 how far the last start got, for ALFLoad
name:	.asciz	"ALF 232C soft ROM"
	.even

| ConfigDev of the card in d0, or 0
find:	movem.l	d2/a5-a6,-(sp)
	movea.l	a6,a5
	lea	expname(pc),a1
	moveq	#0,d0
	jsr	-552(a6)		| OpenLibrary
	tst.l	d0
	beq.s	1f
	movea.l	d0,a6
	suba.l	a0,a0
	move.l	#2049,d0
	moveq	#3,d1
	jsr	-72(a6)			| FindConfigDev
	move.l	d0,d2
	movea.l	a6,a1
	movea.l	a5,a6
	jsr	-414(a6)		| CloseLibrary
	move.l	d2,d0
1:	movem.l	(sp)+,d2/a5-a6
	rts

init1:	lea	step(pc),a0
	moveq	#1,d0
	move.l	d0,(a0)
	bsr.s	find
	tst.l	d0
	beq.s	1f
	movea.l	d0,a0
	bclr	#4,16(a0)		| ERTF_DIAGVALID in cd_Rom.er_Type
	lea	step(pc),a0
	addq.l	#1,(a0)
1:	moveq	#0,d0
	rts

init2:	movem.l	a2-a3,-(sp)
	bsr.s	find
	tst.l	d0
	beq.s	1f
	movea.l	d0,a3
	lea	step(pc),a0
	addq.l	#1,(a0)
	lea	image(pc),a0
	lea	0x80(a0),a2		| the DiagArea
	move.w	4(a2),d0
	jsr	0(a2,d0.w)		| DiagPoint
	tst.l	d0
	beq.s	1f
	lea	step(pc),a0
	addq.l	#1,(a0)
	move.l	a2,28(a3)		| er_DiagArea
	bset	#4,16(a3)
	move.w	2(a2),d0
	lea	-26(a2,d0.w),a1		| the RomTag at its end
	moveq	#0,d1
	jsr	-102(a6)		| InitResident
	tst.l	d0
	beq.s	1f
	lea	step(pc),a0
	addq.l	#1,(a0)
1:	movem.l	(sp)+,a2-a3
	moveq	#0,d0
	rts

expname: .asciz	"expansion.library"
	.balign	4
image:	.incbin	"rom.img"
	.balign	4
_soft_end:
