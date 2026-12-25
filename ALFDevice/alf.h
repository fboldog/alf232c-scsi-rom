/* alfscsi.device - a new driver and boot ROM for the BSC / Elaborate Bytes
 * A.L.F. 3 (ALF 232C) Zorro II SCSI card with an NCR 53C94. Shared definitions.
 * Based on mastercard.device, https://github.com/fboldog/mtec-mastercard
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Board (64 KB Zorro II space, manufacturer 2049, product 3):
 *   $0000-$7FFF  boot ROM, 16 bits wide, two EPROMs
 *   $8000        NCR 53C94 registers, even bytes, register n at +n*2
 *   $A000        jumpers: 0-2 own SCSI ID, 3 LUNs, 4 parity, 5 disconnect, 6-7 login
 *   $A001        read: bit 1 set INT2, clear INT6; write: bit 0 interrupt enable
 *   $D000-$DFFF  data port, words. There is no "data ready" flag: the card holds
 *                the CPU until the chip has a word. With no transfer running it
 *                never lets go and the Amiga freezes, so only block_in() and
 *                block_out() touch it, right after a DMA transfer was started.
 */
#ifndef ALF_H
#define ALF_H

#include <exec/types.h>
#include <exec/libraries.h>
#include <exec/devices.h>
#include <exec/io.h>
#include <exec/ports.h>
#include <exec/tasks.h>
#include <exec/interrupts.h>
#include <exec/lists.h>
#include <devices/timer.h>
#include <dos/dos.h>

static inline void NewList(struct List *l)
{
    l->lh_Head = (struct Node *)&l->lh_Tail;
    l->lh_Tail = 0;
    l->lh_TailPred = (struct Node *)&l->lh_Head;
}

#define ALF_MANUFACTURER 2049
#define ALF_PRODUCT      3

#ifndef ALF_READONLY
#define ALF_READONLY 0          /* 1: every write is refused, for first tests */
#endif

#define ALF_REGS    0x8000
#define ALF_JUMPERS 0xA000
#define ALF_INTREG  0xA001
/* A 68000 reads one word too many at the end of MOVEM from memory. 13 and 11
   longs from here end exactly at $E000, so that word is outside the port. The
   card's original driver uses the same two addresses. */
#define ALF_PORT13  0xDFCC
#define ALF_PORT11  0xDFD4

#define J_ID     0x07
#define J_LUN    0x08
#define J_PARITY 0x10
#define I_INT2   0x02

/* 53C94 registers: read / write */
#define R_TCLO     0x0
#define R_TCMID    0x1
#define R_FIFO     0x2
#define R_CMD      0x3
#define R_STAT     0x4      /* write: destination ID */
#define R_DESTID   0x4
#define R_INTR     0x5      /* write: select time-out */
#define R_TIMEOUT  0x5
#define R_SEQ      0x6
#define R_FFLAGS   0x7
#define R_CFG1     0x8
#define R_CLKCONV  0x9
#define R_CFG2     0xB

/* Commands */
#define C_NOP      0x00
#define C_FLUSH    0x01
#define C_RESET    0x02
#define C_BUSRESET 0x03
#define C_TI       0x10
#define C_ICCS     0x11
#define C_MSGACC   0x12
#define C_SELATN   0x42
#define C_SELATNS  0x43     /* select with ATN and stop after IDENTIFY */
#define C_DMA      0x80

/* Status register */
#define ST_INT     0x80
#define ST_IOE     0x40
#define ST_PE      0x20
#define ST_TC      0x10
#define ST_PHASE   0x07
#define PH_DATAOUT 0
#define PH_DATAIN  1
#define PH_CMD     2
#define PH_STATUS  3
#define PH_MSGOUT  6
#define PH_MSGIN   7

/* Interrupt register */
#define IN_RESET   0x80
#define IN_ILLEGAL 0x40
#define IN_DISC    0x20

#define MAX_TARGET 8
#define MAX_LUN    8

struct ALFUnit {
    struct Unit u;
    UBYTE target, lun;
    UBYTE type;             /* peripheral device type from INQUIRY */
    UBYTE removable;
    UBYTE shift;            /* log2 of the block size, 0 until known */
    UBYTE wprot;            /* write-protected, for TD_PROTSTATUS */
    ULONG blocks;           /* last LBA + 1, 0 if unknown or over 4G */
    ULONG changes;          /* TD_CHANGENUM */
    struct List changeints;
    struct Interrupt *remove;   /* TD_REMOVE's interrupt, or 0 */
    char ident[29];         /* vendor, product, revision from INQUIRY, for the boot menu */
    UBYTE cdboot;           /* a bootable CD was in the drive at the boot menu's scan */
    UBYTE label;            /* ident holds the CD's volume ID instead */
};

/* A partition from an RDB, as the boot menu lists it. */
#define ALF_MAX_PARTS 16
struct ALFPart {
    UBYTE target;
    UBYTE flags;            /* PBFF_BOOTABLE, PBFF_NOMOUNT */
    BYTE bootpri;
    UBYTE index;            /* its place in the RDB's partition list */
    ULONG dostype;
    ULONG mb;
    char name[12];
};

/* Counters for ALFTest and the boot menu. */
struct ALFStats {
    ULONG commands, blocks, bytes;  /* bytes: moved one at a time */
    ULONG sleeps, errors, resets;
    ULONG last_cmd;                 /* the last request that failed: command, error, offset */
    LONG last_err;
    ULONG last_hi, last_lo, last_len;
};

struct ALF {
    struct Library lib;
    UWORD pad;
    BPTR seglist;
    volatile UBYTE *board;
    struct Task *task;
    struct MsgPort *port;       /* the task's request port */
    struct Task *starter;
    ULONG irqsig;
    volatile UBYTE istat, iseq, iintr, ipending;
    volatile UBYTE sleeping;    /* the card's interrupt is on */
    UBYTE ownid, jumpers, int2;
    UBYTE chipok;               /* the chip keeps what is written to it */
    struct Interrupt irq;
    struct MsgPort tport;
    struct timerequest treq;
    struct ALFUnit *units[MAX_TARGET * MAX_LUN];
    ULONG sense_[8];            /* longs keep it aligned */
    ULONG bounce[128];          /* one block, for buffers at odd addresses */
    struct ALFStats st;
    ULONG chunk;                /* bytes per chip transfer of block reads, see ALFCMD_CHUNK */
    UBYTE absent;               /* targets the boot menu's scan found empty */
    UBYTE nparts;
    UBYTE toofar;               /* partitions not mounted: past 4 GB with an old file system */
    UBYTE sel_t, sel_k;         /* the boot menu's "Boot from": target + 1 (0 none), its
                                   partition in the RDB, or 0xFF for the CD */
    struct ALFPart parts[ALF_MAX_PARTS];
};
#define SENSE_LEN 32

/* One SCSI command, as chip_exec runs it. */
struct Cmd {
    UBYTE *cdb;
    UWORD cdblen;
    UBYTE in;               /* data phase is from the target */
    UBYTE status;           /* SCSI status byte */
    UBYTE bulk;             /* the device's blocks are known to be 512 bytes or more */
    UBYTE *data;
    ULONG len;
    ULONG actual;
};

/* ALFCMD_STATS: io_Data points to a struct ALFInfo. */
#define ALFCMD_STATS 0x7FF4
struct ALFInfo {
    struct ALFStats st;
    ULONG board;
    UBYTE ownid, jumpers, int2, readonly, chipok, toofar;
};

/* ALFCMD_CHUNK: io_Length is the number of bytes block reads ask the chip for at
   a time: 512, the default, to 32768, a power of two. For ALFSpeed only: a device
   that stops inside a larger piece, at a bad sector, freezes the Amiga. */
#define ALFCMD_CHUNK 0x7FF5
#define MAX_CHUNK 32768UL

void chip_init(struct ALF *alf);
void chip_busreset(struct ALF *alf);
LONG chip_exec(struct ALF *alf, UBYTE target, UBYTE lun, struct Cmd *c);
void alf_delay(struct ALF *alf, ULONG micros);

extern struct ExecBase *SysBase;
extern struct Library *ExpansionBase;

#endif
