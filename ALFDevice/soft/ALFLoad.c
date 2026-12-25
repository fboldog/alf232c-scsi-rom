/* ALFLoad - tries a new ALF 232C boot ROM without burning EPROMs: puts it in
 * chip RAM and restarts the Amiga with it. Gone after power-off.
 * SPDX-License-Identifier: GPL-3.0-or-later
 *
 * ALFLoad [REMOVE]   returns 5 when the new driver is already running.
 */
__asm("  .text\n  .globl _start\n_start:\n  bra _main\n");
#include <exec/execbase.h>
#include <exec/memory.h>
#include <dos/dos.h>

struct ExecBase *SysBase;
struct DosLibrary *DOSBase;
#include "gen/softstubs.h"

extern UBYTE soft[], soft_end[];
#define NAME "ALF 232C soft ROM"

static void say(const char *s) { VPrintf((STRPTR)s, 0); Flush(Output()); }

static int same(const char *a, const char *b)
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

/* Our block, if it is first in exec's lists. */
static ULONG *installed(void)
{
    ULONG *t = (ULONG *)SysBase->KickTagPtr;
    if (!t || (t[0] & 0x80000001UL) || *(UWORD *)t[0] != 0x4AFC || !same(*(char **)(t[0] + 14), NAME))
        return 0;
    return SysBase->KickMemPtr == (APTR)(t - 6) ? t - 6 : 0;
}

static void unhook(ULONG *b)
{
    SysBase->KickMemPtr = (APTR)b[0];
    SysBase->KickTagPtr = (APTR)(b[8] & 0x7FFFFFFFUL);
}

ULONG main(void)
{
    ULONG args[1] = { 0 }, *b, *old, size = soft_end - soft, a, k;
    struct RDArgs *ra;
    LONG rc = 0;

    SysBase = *(struct ExecBase **)4;
    if (!(DOSBase = (struct DosLibrary *)OpenLibrary((STRPTR)"dos.library", 37)))
        return 20;
    if (!(ra = (struct RDArgs *)ReadArgs((STRPTR)"REMOVE/S", args, 0))) {
        say("Usage: ALFLoad [REMOVE]\n");
        rc = 20;
        goto out;
    }
    FreeArgs(ra);
    old = installed();
    if (args[0]) {
        if (!old) {
            say("The new ALF driver is not in RAM. If it runs, switch the Amiga off to remove it.\n");
            rc = 5;
            goto out;
        }
        Forbid();
        unhook(old);
        SysBase->KickCheckSum = (APTR)SumKickData();
        CacheClearU();
        Permit();
        say("The card's own driver is back after the next restart.\n");
        goto out;
    }
    Forbid();
    k = FindName(&SysBase->DeviceList, (STRPTR)"alfscsi.device");
    Permit();
    if (k) {
        say("The new ALF driver is running.\n");
        rc = 5;
        goto out;
    }
    if (old) {
        static const char *const why[] = {
            "the Amiga did not run it", "no ALF 232C found", "its second step did not run",
            "no memory", "the driver gave up", "it did start"
        };
        say("The new ALF driver is loaded but not running: ");
        say(why[old[25] < 6 ? old[25] : 0]);
        say(".\n");
        rc = 10;
        goto out;
    }
    say("Loading the new ALF driver 0.3" SOFT_TEXT ". The card's ROM is not changed.\n"
        "The Amiga restarts in 8 seconds; Ctrl-C stops that.\n\n"
        "Hold the RIGHT mouse button during the restart for the boot menu.\n"
        "To boot from the hard disk or CD, take this disk out now.\n");
    for (k = 0; k < 16; k++) {
        Delay(25);
        if (SetSignal(0, SIGBREAKF_CTRL_C) & SIGBREAKF_CTRL_C) {
            say("Stopped.\n");
            goto out;
        }
    }
    if (!(b = (ULONG *)AllocMem(size, MEMF_CHIP))) {
        say("Not enough chip memory.\n");
        rc = 20;
        goto out;
    }
    for (k = 0; k < size / 4; k++)
        b[k] = ((ULONG *)soft)[k];
    a = (ULONG)b;
    b[4] = a;                           /* the memory to keep */
    b[5] = size;
    b[6] = a + 36;                      /* the two residents */
    b[7] = a + 62;
    for (k = 0; k < 2; k++) {
        UBYTE *t = (UBYTE *)b + 36 + 26 * k;
        *(ULONG *)(t + 2) = (ULONG)t;
        *(ULONG *)(t + 6) = (ULONG)t + 26;
        *(ULONG *)(t + 14) = a + b[24] + 4 * k;     /* exec keeps one module per name */
        *(ULONG *)(t + 18) = a + b[24] + 4 * k;
        *(ULONG *)(t + 22) = a + b[22 + k];
    }
    Forbid();
    b[0] = (ULONG)SysBase->KickMemPtr;
    b[8] = SysBase->KickTagPtr ? (ULONG)SysBase->KickTagPtr | 0x80000000UL : 0;
    SysBase->KickMemPtr = (APTR)b;
    SysBase->KickTagPtr = (APTR)(b + 6);
    SysBase->KickCheckSum = (APTR)SumKickData();
    CacheClearU();
    ColdReboot();
out:
    CloseLibrary(DOSBase);
    return rc;
}
