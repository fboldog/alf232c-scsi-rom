/* ALFSpeed - measures where the time goes: card, file system or memory.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * ALFSpeed FILE/A,WRITE,LOG/K
 *   FILE   a file of 512 KB or more, on the CD say, to read through its file system
 *   WRITE  a drawer or volume, such as DH0:, for a 4 MB test file, deleted afterwards
 *   LOG    also write the results to this file
 * The devices themselves are only read.
 *
 * The larger chip transfers are for good disks only: at a bad sector they freeze
 * the Amiga (see ALFCMD_CHUNK). The driver is set back to 512 bytes at the end.
 */
__asm("  .text\n  .globl _start\n_start:\n  bra _main\n");
#include <exec/execbase.h>
#include <exec/memory.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <devices/trackdisk.h>
#include "alf.h"
struct DosLibrary *DOSBase;
struct ExecBase *SysBase;
#include "gen/softstubs.h"

#define BIG   0x80000UL         /* the buffer: 512 KB */
#define TOTAL 0x400000UL        /* moved per measurement: 4 MB */

static struct MsgPort mp;
static struct IOStdReq io;
static ULONG arg[8];
static BPTR logfile;

void *memset(void *d, int c, unsigned long n) { UBYTE *p = d; while (n--) *p++ = c; return d; }
void *memcpy(void *d, const void *s, unsigned long n) { UBYTE *p = d; const UBYTE *q = s; while (n--) *p++ = *q++; return d; }

static void out(const char *f)
{
    VPrintf((STRPTR)f, arg);
    Flush(Output());
    if (logfile)
        VFPrintf(logfile, (STRPTR)f, arg);
}

/* 1/50 s */
static ULONG ticks(void)
{
    struct DateStamp d;
    DateStamp(&d);
    return (ULONG)d.ds_Minute * 3000 + d.ds_Tick;
}

static ULONG kbs(ULONG bytes, ULONG t) { return t ? (bytes >> 10) * 50 / t : 0; }

static ULONG commands(void)
{
    static struct ALFInfo info;
    io.io_Command = ALFCMD_STATS;
    io.io_Data = &info;
    io.io_Length = sizeof info;
    return DoIO(&io) ? 0 : info.st.commands;
}

static LONG chunk(ULONG n)
{
    io.io_Command = ALFCMD_CHUNK;
    io.io_Length = n;
    return DoIO(&io);
}

static ULONG sum(const ULONG *p, ULONG bytes)
{
    ULONG s = 0;
    for (bytes >>= 2; bytes--;)
        s = (s << 1 | s >> 31) + *p++;
    return s;
}

/* Reads the first 4 MB of the unit, size bytes at a time. Returns ticks, 0 on an error. */
static ULONG raw(UBYTE *buf, ULONG size, ULONG *check)
{
    ULONG t = ticks(), k;
    for (k = 0; k < TOTAL; k += size) {
        io.io_Command = CMD_READ;
        io.io_Data = buf + (k & (BIG - 1));
        io.io_Length = size;
        io.io_Offset = k;
        if (DoIO(&io)) {
            arg[0] = io.io_Error, arg[1] = k;
            out("   READ ERROR %ld at byte %lu\n");
            return 0;
        }
    }
    t = ticks() - t;
    *check = sum((ULONG *)buf, BIG);
    return t ? t : 1;
}

static void device(UBYTE *buf)
{
    static const ULONG sizes[] = { 0x80000, 0x20000, 0x10000, 0x8000 };
    static const ULONG chunks[] = { 512, 1024, 2048, 4096, 16384 };
    ULONG k, t, ref = 0, s;

    t = ticks();
    for (k = 0; k < 200; k++) {
        io.io_Command = TD_CHANGESTATE;
        DoIO(&io);
    }
    arg[0] = (ticks() - t) * 100;       /* 200 commands, 20 ms ticks: in us */
    out("   a command without data: %lu us\n");
    t = ticks();
    for (k = 0; k < 200; k++) {
        io.io_Command = CMD_READ;
        io.io_Data = buf;
        io.io_Length = 2048;
        io.io_Offset = (k & 1) << 20;
        DoIO(&io);
    }
    arg[0] = (ticks() - t) * 100;
    out("   a 2 KB read: %lu us\n");
    for (k = 0; k < 4; k++) {
        if (!(t = raw(buf, sizes[k], &s)))
            return;
        if (!k)
            ref = s;
        arg[0] = sizes[k] >> 10, arg[1] = kbs(TOTAL, t);
        arg[2] = (ULONG)(s == ref ? "" : "  WRONG DATA");
        out("   reads of %3lu KB: %lu KB/s%s\n");
    }
    for (k = 0; k < 5; k++) {
        if (chunk(chunks[k]))
            return;
        arg[0] = chunks[k];
        out("   chip transfers of %5lu bytes: ");
        t = raw(buf, BIG, &s);
        chunk(512);
        if (!t)
            return;
        arg[0] = kbs(TOTAL, t);
        arg[1] = (ULONG)(s == ref ? "" : "  WRONG DATA");
        out("%lu KB/s%s\n");
    }
}

/* Reads the file from its start until 4 MB have come, size bytes at a time. */
static void fileread(const char *name, UBYTE *buf, ULONG size)
{
    BPTR f = Open((STRPTR)name, MODE_OLDFILE);
    ULONG t, done = 0, c = commands();
    LONG n, idle = 0;
    arg[0] = (ULONG)name;
    if (!f) {
        out("%s: can't be opened\n");
        return;
    }
    t = ticks();
    while (done < TOTAL && idle < 2) {
        if ((n = Read(f, buf, size)) < 0)
            break;
        idle = n ? 0 : idle + 1;
        done += n;
        if ((ULONG)n < size)
            Seek(f, 0, OFFSET_BEGINNING);
    }
    t = ticks() - t;
    Close(f);
    arg[1] = size >> 10, arg[2] = kbs(done, t), arg[3] = commands() - c;
    out("%s, read %lu KB at a time: %lu KB/s, %lu commands\n");
}

/* Writes a 4 MB file, reads it back and deletes it. */
static void filewrite(const char *dir, UBYTE *buf, ULONG size)
{
    static char name[256];
    static const char tmp[] = "ALFSpeed.tmp";
    ULONG t, k, c, l = 0, s;
    BPTR f;
    struct MsgPort *fs;

    while (dir[l] && l < 230)
        name[l] = dir[l], l++;
    if (l && name[l - 1] != ':' && name[l - 1] != '/')
        name[l++] = '/';
    memcpy(name + l, tmp, sizeof tmp);
    arg[0] = (ULONG)dir;
    if ((f = Open((STRPTR)name, MODE_OLDFILE))) {
        Close(f);
        out("%s: there is an ALFSpeed.tmp already, not touched\n");
        return;
    }
    for (k = 0; k < BIG >> 2; k++)
        ((ULONG *)buf)[k] = k * 0x9E3779B9UL;
    s = sum((ULONG *)buf, BIG);
    c = commands();
    t = ticks();
    if (!(f = Open((STRPTR)name, MODE_NEWFILE))) {
        arg[0] = (ULONG)dir;
        out("%s: can't be written\n");
        return;
    }
    fs = ((struct FileHandle *)BADDR(f))->fh_Type;
    for (k = 0; k < TOTAL; k += size)
        if (Write(f, buf + (k & (BIG - 1)), size) != (LONG)size)
            break;
    Close(f);
    if (fs)
        DoPkt(fs, ACTION_FLUSH, 0, 0, 0, 0, 0);
    t = ticks() - t;
    arg[0] = (ULONG)dir, arg[1] = size >> 10, arg[2] = kbs(k, t), arg[3] = commands() - c;
    arg[4] = (ULONG)(k == TOTAL ? "" : "  WRITE FAILED");
    out("%s, write %lu KB at a time: %lu KB/s, %lu commands%s\n");
    if (k == TOTAL && (f = Open((STRPTR)name, MODE_OLDFILE))) {
        ULONG bad = 0;
        c = commands();
        t = 0;
        for (k = 0; k < TOTAL; k += BIG) {
            ULONG t0 = ticks(), m;
            memset(buf, 0, 4);
            for (m = 0; m < BIG; m += size)
                if (Read(f, buf + m, size) != (LONG)size)
                    bad++;
            t += ticks() - t0;
            if (sum((ULONG *)buf, BIG) != s)
                bad++;
        }
        Close(f);
        arg[0] = (ULONG)dir, arg[1] = size >> 10, arg[2] = kbs(TOTAL, t), arg[3] = commands() - c;
        arg[4] = (ULONG)(bad ? "  WRONG DATA" : "");
        out("%s, read %lu KB at a time: %lu KB/s, %lu commands%s\n");
    }
    DeleteFile((STRPTR)name);
}

int main(void)
{
    struct RDArgs *ra;
    ULONG args[3] = { 0, 0, 0 }, unit, open = 0;
    UBYTE *buf, sig;

    SysBase = *(struct ExecBase **)4;
    if (!(DOSBase = (struct DosLibrary *)OpenLibrary((STRPTR)"dos.library", 37)))
        return 20;
    if (!(ra = (struct RDArgs *)ReadArgs((STRPTR)"FILE/A,WRITE,LOG/K", args, 0))) {
        VPrintf((STRPTR)"Usage: ALFSpeed FILE [WRITE drawer] [LOG file]\n", 0);
        CloseLibrary(DOSBase);
        return 20;
    }
    if (args[2])
        logfile = Open((STRPTR)args[2], MODE_NEWFILE);
    sig = AllocSignal(-1);
    mp.mp_Node.ln_Type = NT_MSGPORT;
    mp.mp_SigBit = sig;
    mp.mp_SigTask = (struct Task *)FindTask(0);
    NewList(&mp.mp_MsgList);
    if (!(buf = (UBYTE *)AllocMem(BIG, MEMF_PUBLIC))) {
        out("No memory\n");
        goto end;
    }
    arg[0] = (ULONG)buf;
    out("ALFSpeed 0.3, buffer at $%08lx\n");
    for (unit = 0; unit < 8; unit++) {
        memset(&io, 0, sizeof io);
        io.io_Message.mn_ReplyPort = &mp;
        io.io_Message.mn_Length = sizeof io;
        if (OpenDevice((STRPTR)"alfscsi.device", unit, &io, 0))
            continue;
        io.io_Command = TD_CHANGESTATE;
        if (!DoIO(&io) && !io.io_Actual) {
            arg[0] = unit;
            out("ID %lu\n");
            device(buf);
        }
        CloseDevice(&io);
    }
    /* Any unit will do for the command counter. */
    for (unit = 0; unit < 8 && !open; unit++) {
        memset(&io, 0, sizeof io);
        io.io_Message.mn_ReplyPort = &mp;
        io.io_Message.mn_Length = sizeof io;
        open = !OpenDevice((STRPTR)"alfscsi.device", unit, &io, 0);
    }
    if (!open) {
        out("alfscsi.device found no devices, or is not running.\n");
        goto end;
    }
    fileread((char *)args[0], buf, 0x10000);
    fileread((char *)args[0], buf, BIG);
    filewrite("RAM:", buf, 0x10000);
    if (args[1]) {
        filewrite((char *)args[1], buf, 0x10000);
        filewrite((char *)args[1], buf, BIG);
    }
    CloseDevice(&io);
    out("Done.\n");
end:
    if (buf)
        FreeMem(buf, BIG);
    if (logfile)
        Close(logfile);
    FreeSignal(sig);
    FreeArgs(ra);
    CloseLibrary(DOSBase);
    return 0;
}
