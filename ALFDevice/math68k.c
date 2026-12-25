/* math68k.c - 32-bit multiply and divide for the 68000, which has neither.
 * SPDX-License-Identifier: GPL-3.0-or-later */
#include <exec/types.h>

ULONG __mulsi3(ULONG a, ULONG b)
{
    UWORD ah = a >> 16, al = a, bh = b >> 16, bl = b;
    return (ULONG)al * bl + ((ULONG)(UWORD)((ULONG)ah * bl + (ULONG)al * bh) << 16);
}

static ULONG divmod(ULONG n, ULONG d, ULONG *rem)
{
    ULONG q = 0, r = 0;
    UWORD k;
    for (k = 0; k < 32; k++) {
        ULONG top = r & 0x80000000UL;
        r = r << 1 | n >> 31;
        n <<= 1;
        q <<= 1;
        if (top || r >= d) {
            r -= d;
            q |= 1;
        }
    }
    *rem = r;
    return q;
}

ULONG __udivsi3(ULONG n, ULONG d) { ULONG r; return divmod(n, d, &r); }
ULONG __umodsi3(ULONG n, ULONG d) { ULONG r; divmod(n, d, &r); return r; }
LONG __divsi3(LONG n, LONG d)
{
    ULONG r, q = divmod(n < 0 ? -(ULONG)n : (ULONG)n, d < 0 ? -(ULONG)d : (ULONG)d, &r);
    return (n < 0) != (d < 0) ? -q : q;
}
LONG __modsi3(LONG n, LONG d)
{
    ULONG r;
    divmod(n < 0 ? -(ULONG)n : (ULONG)n, d < 0 ? -(ULONG)d : (ULONG)d, &r);
    return n < 0 ? -r : r;
}
