| diag.s - the DiagArea of the alfscsi.device boot ROM.
| SPDX-License-Identifier: GPL-3.0-or-later
| Based on mastercard.device, https://github.com/fboldog/mtec-mastercard
|
| expansion.library copies this to RAM and calls DiagPoint with a0 = board,
| a2 = this copy, a3 = ConfigDev, a6 = SysBase. DiagPoint copies the driver
| from the ROM at a0 + BLOB into new memory, relocates it and fills the RomTag
| below from the driver's own, with RTF_COLDSTART added. expansion finds that
| RomTag in the copy and exec starts the driver with the other residents.
| ALFLoad's soft ROM calls it the same way with a0 = the image in RAM.
|
| At BLOB, written by pack.py: memory size, stored bytes, relocations, RomTag
| offset (longs); the image; the relocation offsets, one word each.

	.text
da:
	.byte	0x90			| da_Config: word-wide, run at config time
	.byte	0
	.short	da_end-da
	.short	DiagPoint-da
	.short	BootPoint-da
	.short	0, 0, 0

| Called by strap to boot from one of our partitions: start dos.library.
BootPoint:
	lea	dosname(pc),a1
	jsr	-96(a6)			| FindResident
	tst.l	d0
	beq.s	1f
	movea.l	d0,a0
	movea.l	22(a0),a0		| rt_Init
	jsr	(a0)
1:	rts

DiagPoint:
	movem.l	d2-d7/a2-a6,-(sp)
	moveq	#0,d0
	cmp.w	#37,20(a6)		| the driver needs Kickstart 2.04
	bcs.s	9f
	lea	BLOB(a0),a4
	movem.l	(a4)+,d3-d6		| memory, stored bytes, relocations, RomTag
	move.l	d3,d0
	move.l	#0x10001,d1		| MEMF_PUBLIC | MEMF_CLEAR
	jsr	-198(a6)		| AllocMem
	tst.l	d0
	beq.s	9f
	movea.l	d0,a5
	movea.l	d0,a1
	move.l	d0,d2
	lsr.l	#2,d4
1:	move.l	(a4)+,(a1)+
	subq.l	#1,d4
	bne.s	1b
	bra.s	3f
2:	moveq	#0,d1
	move.w	(a4)+,d1
	add.l	d2,0(a5,d1.l)
3:	dbf	d5,2b
	jsr	-636(a6)		| CacheClearU
	lea	0(a5,d6.l),a0		| the driver's RomTag
	lea	rtag(pc),a1		| ours, in this RAM copy
	move.l	a1,2(a1)		| rt_MatchTag
	move.l	a1,d1
	add.l	#26,d1
	move.l	d1,6(a1)		| rt_EndSkip
	move.l	10(a0),10(a1)		| rt_Flags, rt_Version, rt_Type, rt_Pri
	bset	#0,10(a1)		| RTF_COLDSTART
	move.l	14(a0),14(a1)		| rt_Name
	move.l	18(a0),18(a1)		| rt_IdString
	move.l	22(a0),22(a1)		| rt_Init: the driver's autoinit table
	moveq	#1,d0
9:	movem.l	(sp)+,d2-d7/a2-a6
	rts

dosname:
	.asciz	"dos.library"
	.even
rtag:					| must stay last: softrom.s looks for it there
	.short	0x4AFC
	.long	0, 0
	.byte	0, 0, 0, 0
	.long	0, 0, 0
da_end:
