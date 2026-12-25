/* chip.c - the NCR 53C94 on the ALF 232C, as a SCSI initiator.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * One command at a time, asynchronous, no disconnection. The chip is polled for
 * a short while after each step, with the card's interrupt off; a longer wait
 * turns it on and sleeps. The interrupt server turns it off again, so it never
 * fires twice.
 *
 * Whole 512-byte blocks of READ and WRITE commands go through the data port.
 * Everything else moves one byte at a time through the chip's FIFO, which can't
 * freeze the Amiga when a device sends less than was asked for. The setup values
 * and both methods are those of the card's original driver, whose behaviour was
 * studied for this; no code was taken from it.
 */
#include <exec/execbase.h>
#include <exec/errors.h>
#include <devices/scsidisk.h>
#include "alf.h"
#include "gen/stubs.h"

#define REG(alf, n) ((alf)->board[ALF_REGS + ((n) << 1)])
#ifndef FAST_POLLS
#define FAST_POLLS 400          /* card reads before sleeping, about 0.5-1.5 ms */
#endif
#define MAX_STEPS  64           /* bus phases without data, against endless loops */
#define BLK        512UL

static inline void wr(struct ALF *alf, int n, UBYTE v) { REG(alf, n) = v; }
static inline UBYTE rd(struct ALF *alf, int n) { return REG(alf, n); }

static LONG chip_error(UBYTE st)
{
    return st & ST_PE ? HFERR_Parity : st & ST_IOE ? HFERR_DMA : 0;
}

/* One block between the data port and memory at an even address. A MOVEM of 13
   longs nine times and one of 11 make 512 bytes; see alf.h for the addresses. */
void block_in(volatile UBYTE *board __asm("a0"), void *buf __asm("a1"));
void block_out(volatile UBYTE *board __asm("a0"), const void *buf __asm("a1"));
#define R13 "d0-d7/a0-a3/a6"
#define R11 "d0-d7/a0-a2"
__asm(
"  .text\n"
"  .even\n"
"_block_in:\n"
"  movem.l d2-d7/a2-a6,-(sp)\n"
"  movea.l a1,a4\n"
"  lea 0x7fcc(a0),a5\n"
"  lea 0x6000(a5),a5\n"                 /* board + ALF_PORT13 */
"  .rept 9\n"
"  movem.l (a5)," R13 "\n"
"  movem.l " R13 ",(a4)\n"
"  lea 52(a4),a4\n"
"  .endr\n"
"  movem.l 8(a5)," R11 "\n"             /* board + ALF_PORT11 */
"  movem.l " R11 ",(a4)\n"
"  movem.l (sp)+,d2-d7/a2-a6\n"
"  rts\n"
"_block_out:\n"
"  movem.l d2-d7/a2-a6,-(sp)\n"
"  movea.l a1,a4\n"
"  lea 0x7fcc(a0),a5\n"
"  lea 0x6000(a5),a5\n"
"  .rept 9\n"
"  movem.l (a4)+," R13 "\n"
"  movem.l " R13 ",(a5)\n"
"  .endr\n"
"  movem.l (a4)+," R11 "\n"
"  movem.l " R11 ",8(a5)\n"
"  movem.l (sp)+,d2-d7/a2-a6\n"
"  rts\n");

/* Takes over a finished step. Reading R_INTR clears the chip's interrupt. */
static int latch(struct ALF *alf)
{
    UBYTE st = rd(alf, R_STAT);
    if (!(st & ST_INT))
        return 0;
    alf->istat = st;
    alf->iseq = rd(alf, R_SEQ);
    alf->iintr = rd(alf, R_INTR);
    return 1;
}

/* Interrupt server. The card's interrupt is only on while the task sleeps. */
LONG alf_irq(struct ALF *alf __asm("a1"))
{
    if (!alf->sleeping || !latch(alf))
        return 0;
    alf->board[ALF_INTREG] = 0;
    alf->sleeping = 0;
    alf->ipending = 1;
    Signal(alf->task, alf->irqsig);
    return 1;
}
__asm(
"  .text\n"
"  .globl _alf_irq_entry\n"
"_alf_irq_entry:\n"
"  jsr _alf_irq\n"
"  tst.l d0\n"
"  rts\n");

void alf_delay(struct ALF *alf, ULONG micros)
{
    alf->treq.tr_node.io_Command = TR_ADDREQUEST;
    alf->treq.tr_time.tv_secs = micros / 1000000;
    alf->treq.tr_time.tv_micro = micros % 1000000;
    DoIO((struct IORequest *)&alf->treq);
}

/* Waits for the chip to finish a step; returns 0 after the time-out. */
static int wait_int(struct ALF *alf, ULONG secs)
{
    UWORD k;
    for (k = 0; k < FAST_POLLS; k++)
        if (latch(alf))
            return 1;
    alf->st.sleeps++;
    alf->ipending = 0;
    SetSignal(0, alf->irqsig);
    alf->treq.tr_node.io_Command = TR_ADDREQUEST;
    alf->treq.tr_time.tv_secs = secs;
    alf->treq.tr_time.tv_micro = 0;
    SendIO((struct IORequest *)&alf->treq);
    alf->sleeping = 1;
    alf->board[ALF_INTREG] = 1;
    while (!alf->ipending && !CheckIO((struct IORequest *)&alf->treq))
        Wait(alf->irqsig | (1UL << alf->tport.mp_SigBit));
    Disable();
    alf->board[ALF_INTREG] = 0;
    alf->sleeping = 0;
    Enable();
    if (!CheckIO((struct IORequest *)&alf->treq))
        AbortIO((struct IORequest *)&alf->treq);
    WaitIO((struct IORequest *)&alf->treq);
    return alf->ipending || latch(alf);
}

void chip_init(struct ALF *alf)
{
    alf->board[ALF_INTREG] = 0;
    wr(alf, R_CMD, C_RESET);
    wr(alf, R_CMD, C_NOP);
    wr(alf, R_CLKCONV, 5);              /* about 25 MHz */
    wr(alf, R_TIMEOUT, 0x99);           /* 250 ms selection time-out */
    wr(alf, R_CFG2, 0x48);              /* keep the phase until R_INTR is read; SCSI-2 */
    wr(alf, R_CFG1, 0xC0 | (alf->jumpers & J_PARITY) | alf->ownid);   /* slow cable, no bus reset interrupt */
    alf->chipok = rd(alf, R_CFG1) == (0xC0 | (alf->jumpers & J_PARITY) | alf->ownid);
    (void)rd(alf, R_INTR);
}

/* Resets the SCSI bus, then waits the 250 ms the standard allows a device
   before it must answer selection. */
void chip_busreset(struct ALF *alf)
{
    alf->st.resets++;
    wr(alf, R_CMD, C_BUSRESET);
    alf_delay(alf, 1000);
    chip_init(alf);
    alf_delay(alf, 250000);
}

/* Only these send exactly the blocks they were asked for. */
static int is_block_cmd(struct Cmd *c)
{
    if (!c->bulk || !c->len || (c->len & (BLK - 1)))
        return 0;
    switch (c->cdb[0]) {
    case 0x08: case 0x28: case 0xA8: case 0x88:
        return c->in;
    case 0x0A: case 0x2A: case 0xAA: case 0x8A: case 0x2E:
        return !c->in;
    }
    return 0;
}

/* Empties the chip's FIFO into the buffer. */
static UBYTE *drain(struct ALF *alf, struct Cmd *c, UBYTE *p)
{
    UBYTE n = rd(alf, R_FFLAGS) & 0x1F;
    while (n-- && c->actual < c->len) {
        *p++ = rd(alf, R_FIFO);
        c->actual++;
        alf->st.bytes++;
    }
    return p;
}

static LONG data_phase(struct ALF *alf, struct Cmd *c, int blocks)
{
    UBYTE want = c->in ? PH_DATAIN : PH_DATAOUT;
    UBYTE *p = c->data + c->actual;
    ULONG chunk = BLK, n;
    LONG err;

    if (blocks) {
        if (c->in && alf->chunk && !((ULONG)p & 1))
            chunk = alf->chunk;
        wr(alf, R_TCLO, 0);             /* loaded again by every DMA command */
        wr(alf, R_TCMID, chunk >> 8);
    }
    while ((alf->istat & ST_PHASE) == want && !(alf->iintr & IN_DISC)) {
        if (c->actual >= c->len)
            return HFERR_Phase;         /* the target wants more than we have */
        if (blocks) {
            int odd = (ULONG)p & 1;
            UWORD k;
            UBYTE *b = (UBYTE *)alf->bounce;
            wr(alf, R_CMD, C_FLUSH);
            if (c->in) {
                while (chunk > c->len - c->actual) {
                    chunk >>= 1;        /* the rest of the request, still whole blocks */
                    wr(alf, R_TCMID, chunk >> 8);
                }
                wr(alf, R_CMD, C_DMA | C_TI);
                for (n = 0; n < chunk; n += BLK)
                    block_in(alf->board, odd ? b : p + n);
                if (odd)
                    for (k = 0; k < BLK; k++)
                        p[k] = b[k];
            } else {
                if (odd)
                    for (k = 0; k < BLK; k++)
                        b[k] = p[k];
                wr(alf, R_CMD, C_DMA | C_TI);
                block_out(alf->board, odd ? b : p);
            }
            if (!wait_int(alf, 30))
                return HFERR_DMA;
            if ((err = chip_error(alf->istat)))
                return err;
            if (!c->in && (k = rd(alf, R_FFLAGS) & 0x1F)) {
                c->actual += BLK - k;   /* the target stopped early */
                wr(alf, R_CMD, C_FLUSH);
                return HFERR_DMA;
            }
            c->actual += chunk;
            p += chunk;
            alf->st.blocks += chunk >> 9;
            continue;
        }
        if (!c->in) {
            wr(alf, R_CMD, C_FLUSH);
            wr(alf, R_FIFO, *p);
        }
        wr(alf, R_CMD, C_TI);
        if (!wait_int(alf, 30))
            return HFERR_Phase;
        if ((err = chip_error(alf->istat)))
            return err;
        if (c->in) {
            p = drain(alf, c, p);
            (void)latch(alf);           /* emulators interrupt again here */
        } else {
            if ((alf->istat & ST_PHASE) != want && (rd(alf, R_FFLAGS) & 0x1F))
                break;                  /* not taken: the target went on */
            p++;
            c->actual++;
            alf->st.bytes++;
        }
    }
    if (c->in && !blocks)
        drain(alf, c, p);               /* what came in just before the phase changed */
    return 0;
}

static LONG run(struct ALF *alf, UBYTE target, UBYTE lun, struct Cmd *c, int *reset)
{
    UWORD k;
    int steps = 0, cdb_left = c->cdblen > 12, blocks = is_block_cmd(c);
    LONG err;

    *reset = 0;
    c->actual = 0;
    c->status = 0xFF;
    (void)latch(alf);                   /* nothing old may count as an answer */
    wr(alf, R_CMD, C_FLUSH);
    wr(alf, R_DESTID, target);
    wr(alf, R_FIFO, 0x80 | lun);        /* IDENTIFY, no disconnection */
    /* IDENTIFY and a 16-byte command don't fit in the 16-byte FIFO: then stop
       after IDENTIFY and send the command in its own phase. */
    if (!cdb_left)
        for (k = 0; k < c->cdblen; k++)
            wr(alf, R_FIFO, c->cdb[k]);
    wr(alf, R_CMD, cdb_left ? C_SELATNS : C_SELATN);
    if (!wait_int(alf, 2)) {
        chip_init(alf);
        return HFERR_SelTimeout;
    }
    if (alf->iintr & IN_DISC) {
        wr(alf, R_CMD, C_FLUSH);
        return HFERR_SelTimeout;        /* nobody answered */
    }
    *reset = 1;                         /* from here an error leaves the bus busy */
    for (;;) {
        if ((err = chip_error(alf->istat)))
            return err;
        if ((alf->iintr & (IN_DISC | IN_ILLEGAL | IN_RESET)) || ++steps > MAX_STEPS)
            return HFERR_Phase;
        switch (alf->istat & ST_PHASE) {
        case PH_DATAOUT:
        case PH_DATAIN:
            if ((alf->istat & ST_PHASE) != (c->in ? PH_DATAIN : PH_DATAOUT))
                return HFERR_Phase;
            if ((err = data_phase(alf, c, blocks)))
                return err;
            continue;                   /* it ends with the next phase latched */
        case PH_STATUS:
            wr(alf, R_CMD, C_FLUSH);
            wr(alf, R_CMD, C_ICCS);
            if (!wait_int(alf, 5))
                return HFERR_Phase;
            if ((err = chip_error(alf->istat)))
                return err;
            c->status = rd(alf, R_FIFO);
            (void)rd(alf, R_FIFO);      /* COMMAND COMPLETE */
            wr(alf, R_CMD, C_MSGACC);
            if (!wait_int(alf, 5))
                return HFERR_Phase;
            return chip_error(alf->istat);
        case PH_MSGIN:
            wr(alf, R_CMD, C_FLUSH);
            wr(alf, R_CMD, C_TI);
            if (!wait_int(alf, 5))
                return HFERR_Phase;
            (void)rd(alf, R_FIFO);
            wr(alf, R_CMD, C_MSGACC);
            break;
        case PH_MSGOUT:
            wr(alf, R_CMD, C_FLUSH);
            wr(alf, R_FIFO, 0x08);      /* NO OPERATION */
            wr(alf, R_CMD, C_TI);
            break;
        case PH_CMD:
            if (!cdb_left)
                return HFERR_Phase;
            cdb_left = 0;
            wr(alf, R_CMD, C_FLUSH);
            for (k = 0; k < c->cdblen; k++)
                wr(alf, R_FIFO, c->cdb[k]);
            wr(alf, R_CMD, C_TI);
            break;
        default:
            return HFERR_Phase;
        }
        if (!wait_int(alf, 30))
            return HFERR_Phase;
    }
}

LONG chip_exec(struct ALF *alf, UBYTE target, UBYTE lun, struct Cmd *c)
{
    int reset;
    LONG err = run(alf, target, lun, c, &reset);
    alf->st.commands++;
    if (err && reset) {
        alf->st.errors++;
        chip_busreset(alf);
    }
    return err;
}
