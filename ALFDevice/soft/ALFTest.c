/* ALFTest - shows what alfscsi.device finds and checks that it reads right.
 * It only reads. SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Each disk and CD: 1 MB at the start and one at the end are read twice through
 * the data port and compared, and 32 KB of each compared with the same blocks
 * read byte by byte through the chip, a separate path.
 *
 * ALFTest [LOG file]   also appends everything to a file. The file is closed and
 * flushed to the disk before each read test, so that a freeze leaves a trace.
 */
__asm("  .text\n  .globl _start\n_start:\n  bra _main\n");
#include <exec/execbase.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <devices/scsidisk.h>
#include <devices/trackdisk.h>
#include "alf.h"
struct DosLibrary *DOSBase;
struct ExecBase *SysBase;
#include "gen/softstubs.h"

#define BIG   0x100000UL
#define SMALL 0x8000UL

static struct MsgPort mp;
static struct IOStdReq io;
static ULONG arg[8];
static UBYTE sensebuf[32];

void *memset(void *d, int c, unsigned long n) { UBYTE *p = d; while (n--) *p++ = c; return d; }
void *memcpy(void *d, const void *s, unsigned long n) { UBYTE *p = d; const UBYTE *q = s; while (n--) *p++ = *q++; return d; }

static const char *logname;
static BPTR logfile;

/* Opens the log at its end. */
static void log_open(void)
{
    if (logname && (logfile = Open((STRPTR)logname, MODE_READWRITE)))
        Seek(logfile, 0, OFFSET_END);
}

/* Closes the log and has the file system write everything out. */
static void log_close(void)
{
    struct MsgPort *fs;
    if (!logfile)
        return;
    fs = ((struct FileHandle *)BADDR(logfile))->fh_Type;
    if (!Close(logfile))
        logname = 0;
    logfile = 0;
    if (fs)
        DoPkt(fs, ACTION_FLUSH, 0, 0, 0, 0, 0);
}

static void logonly(const char *f)
{
    if (logfile)
        VFPrintf(logfile, (STRPTR)f, arg);
}

static void out(const char *f)
{
    VPrintf((STRPTR)f, arg);
    Flush(Output());
    logonly(f);
}

/* Notes in the log what comes next and gets it onto the disk. */
static void checkpoint(const char *f)
{
    if (logfile) {
        logonly(f);
        log_close();
        log_open();
    }
}

static ULONG ticks(void)
{
    struct DateStamp d;
    DateStamp(&d);
    return d.ds_Minute * 3000 + d.ds_Tick;
}

static LONG scsi(UBYTE *cdb, UWORD n, void *data, ULONG len, ULONG *actual)
{
    struct SCSICmd sc;
    LONG err;
    memset(&sc, 0, sizeof sc);
    sc.scsi_Data = data;
    sc.scsi_Length = len;
    sc.scsi_Command = cdb;
    sc.scsi_CmdLength = n;
    sc.scsi_Flags = SCSIF_READ | SCSIF_AUTOSENSE;
    sc.scsi_SenseData = sensebuf;
    sc.scsi_SenseLength = sizeof sensebuf;
    io.io_Command = HD_SCSICMD;
    io.io_Data = &sc;
    io.io_Length = sizeof sc;
    err = DoIO(&io);
    *actual = sc.scsi_Actual;
    return err;
}

static int check(ULONG *a, ULONG *b, ULONG *c, ULONG lba, ULONG shift, ULONG blocks)
{
    ULONG n = BIG >> shift, t, k, got;
    UBYTE cdb[10] = { 0x28 };
    ULONG *buf[2] = { a, b };
    if (n > blocks)
        n = blocks;
    arg[0] = lba;
    checkpoint("     (reading from block %lu)\n");
    t = ticks();
    for (k = 0; k < 2; k++) {
        io.io_Command = TD_READ64;
        io.io_Data = buf[k];
        io.io_Length = n << shift;
        io.io_Actual = lba >> (32 - shift);     /* the high half of the offset */
        io.io_Offset = lba << shift;
        if (DoIO(&io)) {
            arg[0] = lba, arg[1] = io.io_Error;
            out("     block %lu: READ ERROR %ld\n");
            return 1;
        }
    }
    t = ticks() - t;
    for (k = 0; k < n << shift >> 2; k++)
        if (a[k] != b[k]) {
            arg[0] = lba, arg[1] = k * 4;
            out("     block %lu: two reads DIFFER at byte %lu\n");
            return 1;
        }
    arg[0] = lba;
    arg[1] = t ? (n << shift >> 10) * 100 / t : 0;
    if (n > SMALL >> shift)
        n = SMALL >> shift;
    cdb[2] = lba >> 24, cdb[3] = lba >> 16, cdb[4] = lba >> 8, cdb[5] = lba, cdb[8] = n;
    /* Two bytes more than it sends: not whole blocks, so not the data port. */
    if (scsi(cdb, 10, c, (n << shift) + 2, &got) || got != n << shift) {
        arg[1] = io.io_Error, arg[2] = got;
        out("     block %lu: byte-by-byte read ERROR %ld, %lu bytes\n");
        return 1;
    }
    for (k = 0; k < got >> 2; k++)
        if (a[k] != c[k]) {
            if (k == (got >> 2) - 1 && !((a[k] ^ c[k]) >> 8)) {
                arg[1] = a[k] & 255, arg[2] = c[k] & 255;
                out("     block %lu: only the last single byte differs (%lu, %lu): normal in an emulator only\n");
                return 0;
            }
            arg[1] = k * 4;
            out("     block %lu: data port and byte-by-byte read DIFFER at byte %lu\n");
            return 1;
        }
    out("     block %lu: reads agree, %lu KB/s\n");
    return 0;
}

/* What the driver looks at to decide whether a CD boots. */
static void show_cd(UBYTE *buf)
{
    UBYTE cdb[10] = { 0x28, 0, 0, 0, 0, 16, 0, 0, 1, 0 };
    ULONG got;
    int k;
    if (scsi(cdb, 10, buf, 2048, &got) || got != 2048) {
        out("     the volume descriptor can't be read\n");
        return;
    }
    if (buf[0] != 1 || buf[1] != 'C' || buf[2] != 'D' || buf[3] != '0' || buf[4] != '0' || buf[5] != '1') {
        out("     no ISO 9660 volume descriptor in block 16\n");
        return;
    }
    for (k = 71; k > 39 && buf[k] <= ' '; k--)
        ;
    buf[k + 1] = 0;                     /* volume ID, 40-71 */
    arg[1] = (ULONG)(buf + 40);
    for (k = 39; k > 7 && buf[k] <= ' '; k--)
        ;
    if (k < 39)
        buf[k + 1] = 0;                 /* system ID, 8-39 */
    else
        buf[39] = 0;
    arg[0] = (ULONG)(buf + 8);
    out("     ISO 9660, system \"%s\", volume \"%s\"\n");
}

ULONG main(void)
{
    struct RDArgs *ra;
    struct Process *me;
    APTR oldwin;
    ULONG args[1] = { 0 };
    ULONG *a = 0, *b = 0, *c = 0, unit, got, bad = 0, devs = 0;
    UBYTE sig;
    struct ALFInfo info;

    SysBase = *(struct ExecBase **)4;
    if (!(DOSBase = (struct DosLibrary *)OpenLibrary((STRPTR)"dos.library", 37)))
        return 20;
    if (!(ra = (struct RDArgs *)ReadArgs((STRPTR)"LOG/K", args, 0))) {
        VPrintf((STRPTR)"Usage: ALFTest [LOG file]\n", 0);
        CloseLibrary(DOSBase);
        return 20;
    }
    me = (struct Process *)FindTask(0);
    oldwin = me->pr_WindowPtr;
    me->pr_WindowPtr = (APTR)-1;        /* a write-protected disk: no requester */
    logname = (const char *)args[0];
    log_open();
    arg[0] = SysBase->LibNode.lib_Version, arg[1] = SysBase->SoftVer;
    arg[2] = SysBase->AttnFlags;
    arg[3] = AvailMem(MEMF_CHIP) >> 10, arg[4] = AvailMem(MEMF_FAST) >> 10;
    logonly("---- ALFTest, exec %ld.%ld, CPU flags $%lx, free chip %lu KB, fast %lu KB\n");
    memset(&mp, 0, sizeof mp);
    sig = AllocSignal(-1);
    mp.mp_Node.ln_Type = NT_MSGPORT;
    mp.mp_SigBit = sig;
    mp.mp_SigTask = (struct Task *)FindTask(0);
    NewList(&mp.mp_MsgList);
    a = (ULONG *)AllocMem(BIG, MEMF_PUBLIC);
    b = (ULONG *)AllocMem(BIG, MEMF_PUBLIC);
    c = (ULONG *)AllocMem(SMALL + 4, MEMF_PUBLIC);
    if (!a || !b || !c)
        out("No memory for the read test: devices are only listed.\n");
    for (unit = 0; unit < 8; unit++) {
        UBYTE inq[36], cdb[6] = { 0x12, 0, 0, 0, sizeof inq, 0 };
        ULONG cap[2] = { 0, 0 }, shift = 0;
        UBYTE cdc[10] = { 0x25 };
        memset(&io, 0, sizeof io);
        io.io_Message.mn_ReplyPort = &mp;
        io.io_Message.mn_Length = sizeof io;
        if (OpenDevice("alfscsi.device", unit, &io, 0))
            continue;
        if (!devs++) {
            io.io_Command = ALFCMD_STATS;
            io.io_Data = &info;
            io.io_Length = sizeof info;
            if (!DoIO(&io)) {
                arg[0] = (ULONG)((struct Library *)io.io_Device)->lib_IdString;
                arg[1] = info.board, arg[2] = info.ownid;
                arg[3] = (ULONG)(info.jumpers & J_PARITY ? "on" : "off");
                arg[4] = info.int2 ? 2 : 6;
                arg[5] = (ULONG)(info.chipok ? "OK" : "NOT ANSWERING");
                out("%s\nBoard $%lx, card ID %ld, parity %s, INT%ld, 53C94 %s\n\n");
            }
        }
        memset(inq, 0, sizeof inq);
        arg[0] = unit;
        if (scsi(cdb, 6, inq, sizeof inq, &got)) {
            out("%ld    INQUIRY failed\n");
            bad++;
        } else {
            inq[32] = 0;
            arg[1] = (ULONG)(inq + 8), arg[2] = inq[0] & 31;
            out("%ld    %s  type %ld\n");
            if (((inq[0] & 31) == 0 || (inq[0] & 31) == 5) && !scsi(cdc, 10, cap, 8, &got)) {
                while (shift < 16 && 1UL << shift != cap[1])
                    shift++;
                if ((inq[0] & 31) == 5 && shift == 11 && c)
                    show_cd((UBYTE *)c);
                if (shift >= 9 && shift <= 12) {
                    ULONG n = BIG >> shift;
                    arg[0] = cap[0] + 1, arg[1] = cap[1];
                    arg[2] = (cap[0] + 1) >> (20 - shift);
                    out("     %lu blocks of %lu bytes, %lu MB\n");
                    if (a && b && c) {
                        bad += check(a, b, c, 0, shift, cap[0] + 1);
                        if (cap[0] >= n)
                            bad += check(a, b, c, cap[0] + 1 - n, shift, n);
                    }
                }
            } else
                out("     no disk, or not ready\n");
        }
        io.io_Command = ALFCMD_STATS;
        io.io_Data = &info;
        io.io_Length = sizeof info;
        DoIO(&io);
        CloseDevice(&io);
    }
    if (!devs) {
        out("alfscsi.device found no devices, or is not running.\n");
        bad++;
    } else {
        memcpy(arg, &info.st, 6 * sizeof(ULONG));
        out("\n%lu commands, %lu blocks, %lu single bytes, %lu sleeps, %lu errors, %lu bus resets\n");
        if (info.toofar) {
            arg[0] = info.toofar;
            out("%ld partition(s) not mounted: they reach past 4 GB, which this\n"
                "FastFileSystem can't do. Use a newer one, from AmigaOS 3.1.4 or 3.2.\n");
        }
        if (info.st.last_err) {
            memcpy(arg, &info.st.last_cmd, 5 * sizeof(ULONG));
            out("Last failed request: command $%lx, error %ld, offset $%lx:%08lx, length $%lx\n");
        }
        out(bad ? "RESULT: FAILED\n" : "RESULT: OK\n");
    }
    if (logname) {
        int open = logfile != 0;
        log_close();
        arg[0] = args[0];
        VPrintf((STRPTR)(open && logname ? "Saved in %s\n" : "NOT saved: %s can't be written. Is the disk write-protected or full?\n"), arg);
    }
    me->pr_WindowPtr = oldwin;
    FreeArgs(ra);
    if (a) FreeMem(a, BIG);
    if (b) FreeMem(b, BIG);
    if (c) FreeMem(c, SMALL + 4);
    FreeSignal(sig);
    CloseLibrary(DOSBase);
    return bad ? 10 : 0;
}
