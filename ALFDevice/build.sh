#!/bin/sh
# Builds the boot ROMs, tools and boot disks into build/. Needs the Bebbo
# toolchain in /opt/amiga, the NDK 3.2 (NDK=folder) and xdftool.
cd "$(dirname "$0")" || exit 1
N=${NDK:-$HOME/amiga/AmigaOS/AmigaOS3.2/NDK3.2}
PATH=/opt/amiga/bin:$PATH
mkdir -p gen build
gs() { python3 tools/genstubs.py "$N" "$@"; }
gs exec=SysBase:FindTask,Forbid,Permit,Disable,Enable,AllocMem,FreeMem,AllocSignal,Signal,Wait,SetSignal,WaitPort,GetMsg,PutMsg,ReplyMsg,AddTask,AddTail,AddHead,Remove,Cause,FindName,OpenLibrary,CloseLibrary,OpenDevice,DoIO,SendIO,CheckIO,WaitIO,AbortIO,AddIntServer,OpenResource,CacheClearU \
   expansion=ExpansionBase:FindConfigDev,MakeDosNode,AddBootNode > gen/stubs.h || exit 1
gs exec=SysBase:Wait,OpenLibrary,CloseLibrary,FindResident,InitResident \
   intuition=IntuitionBase:OpenScreenTagList,CloseScreen,OpenWindowTagList,CloseWindow,GetScreenDrawInfo,FreeScreenDrawInfo \
   graphics=GfxBase:SetAPen,Move,Draw,Text,TextLength \
   gadtools=GadToolsBase:GetVisualInfoA,FreeVisualInfo,CreateContext,CreateGadgetA,FreeGadgets,GT_GetIMsg,GT_ReplyIMsg,GT_RefreshWindow,GT_BeginRefresh,GT_EndRefresh,DrawBevelBoxA > gen/bootstubs.h || exit 1
gs dos=DOSBase:MakeDosEntry,AddDosEntry,RemDosEntry,FreeDosEntry,AttemptLockDosList,UnLockDosList > gen/cdfsstubs.h || exit 1
gs exec=SysBase:FindTask,Forbid,Permit,AllocMem,FreeMem,AllocSignal,FreeSignal,SetSignal,FindName,OpenLibrary,CloseLibrary,OpenDevice,CloseDevice,DoIO,SumKickData,CacheClearU,ColdReboot,AvailMem \
   dos=DOSBase:Open,Close,Read,Write,DeleteFile,Seek,DoPkt,VFPrintf,VPrintf,Flush,Output,ReadArgs,FreeArgs,Delay,DateStamp > gen/softstubs.h || exit 1
CF="-Os -m68000 -noixemul -nostdlib -nostartfiles -fno-builtin -fomit-frame-pointer -fno-toplevel-reorder
    -Wall -Wextra -Wno-pointer-sign -Wno-array-bounds -I. -Itools -I$N/Include_H"
m68k-amigaos-as -m68000 --defsym BLOB=0x180 -o gen/diag.o rom/diag.s || exit 1
m68k-amigaos-gcc $CF -s -o build/ALFTest soft/ALFTest.c math68k.c || exit 1
m68k-amigaos-gcc $CF -s -o build/ALFSpeed soft/ALFSpeed.c math68k.c || exit 1
for V in "ro:1: (READ ONLY)" "rw:0:"; do
    K=${V%%:*}; R=${V#*:}; T=${R#*:}; R=${R%%:*}
    m68k-amigaos-gcc $CF $EXTRA -DROM_BUILD -DALF_READONLY=$R -o gen/driver-$K.hunk dev.c chip.c bootui.c math68k.c || exit 1
    python3 rom/pack.py gen/driver-$K.hunk gen/diag.o build/alfscsi-$K || exit 1
    cp build/alfscsi-$K.bin gen/rom.img
    m68k-amigaos-as -m68000 -Igen -o gen/softrom.o soft/softrom.s || exit 1
    m68k-amigaos-gcc $CF -s "-DSOFT_TEXT=\"$T\"" -o build/ALFLoad-$K soft/ALFLoad.c gen/softrom.o || exit 1
    xdftool -f build/ALFBoot-$K.adf format ALFBOOT ffs + boot install + makedir C + makedir S \
        + write disk/startup-sequence S/Startup-Sequence + write build/ALFLoad-$K C/ALFLoad \
        + write build/ALFTest C/ALFTest + write build/ALFSpeed C/ALFSpeed || exit 1
done
