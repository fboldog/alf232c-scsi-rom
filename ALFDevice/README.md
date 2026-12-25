# alfscsi.device

A new driver and boot ROM for the BSC / Elaborate Bytes A.L.F. 3 (ALF 232C)
Zorro II SCSI card with an NCR 53C94. It needs Kickstart 2.04 or later and any
68000 to 68060.

**Status: 0.3.** Tested on a real A2000 with a 68030 and a BlueSCSI v2, loaded from
the floppy: reads at about 2.4 MB/s without errors, boots the AmigaOS 3.2 CD (also
from a CD-ROM drive), AmigaOS 3.2 installed on the hard disk and booted from it, and
662 MB of files written, partly past 4 GB, all identical to the CD. **Not yet tried
from real EPROMs.** The logs are in [logs](../logs).

- The whole disk through normal I/O, with the TD64, NSD and ETD commands
- Partitions over 2 GB; past 4 GB with a file system that can do it (the
  FastFileSystem of AmigaOS 3.1.4 or 3.2, or one in the disk's RDB)
- Boots from disks and from CDs, with [romcdfs](../external/romcdfs) as CD file system
- Boot menu: devices, partitions and the driver's state
- Can be tried from a floppy, without changing the card's ROMs

Not there: disconnection, synchronous transfer, more than one command at a time.

## The boot menu

Hold the **right mouse button** during a restart. The menu lists the devices with their
partitions, and the driver's state below them. "Boot from" chooses the partition or CD
to boot, and "Skip card this boot" leaves the card's partitions out for one boot.

![The boot menu, in Amiberry: a disk with three partitions and the AmigaOS 3.2 CD](../images/bootmenu.png)

## Trying it, without burning anything

`ALFLoad` puts the new ROM in chip memory and restarts the Amiga with it. The
card's own ROM stays silent until you switch off. The disk needs no AmigaDOS files.

1. Boot **`build/ALFBoot-ro.adf`**. This version refuses every write.
2. It restarts after 8 seconds and boots the floppy again. `ALFTest` now lists
   the devices and checks the reads. It should end with `RESULT: OK`. The output
   is also appended to `ALFTest.log` on the floppy, unless that is write-protected.
3. For the boot menu, hold the **right mouse button** during a restart
   (Ctrl-Amiga-Amiga). It boots what "Boot from" shows, even with the floppy
   in. Without the menu, take the floppy out to boot from the hard disk or CD.
   No "Boot from" line means nothing bootable was found.
   A system that writes at start-up will complain with the read-only version.
4. Only when all that works: `build/ALFBoot-rw.adf`, first with a disk whose
   contents you can lose.

To go back, switch the Amiga off, or run `ALFLoad REMOVE` and restart.

If the Amiga freezes: the card stops the CPU while it waits for data, so a
transfer that never comes can't time out. Switch off and note what was on screen.

`ALFTest` reads 1 MB at the start and end of each disk twice and compares, then
compares 32 KB with the same blocks read byte by byte, another path through the
chip. "Only the last single byte differs" is an emulator's fault; on a real card
it would be a bug here.

## Speed

`ALFSpeed CD0:ADF/Locale.adf DH0: LOG SYS:ALFSpeed.log` measures the devices, the
file systems and the RAM disk separately, and tries larger chip transfers. It writes
a 4 MB file to `DH0:` and deletes it. Use good disks only: at a bad sector the larger
transfers can freeze the Amiga.

Since 0.3 the driver ignores a partition's Mask. The usual one, `0x00FFFFFE`, made
the FastFileSystem write memory above 16 MB one block at a time: 1831 commands for
an 880 KB file, now 67.

A 4096-byte file system block size (in HDToolBox; needs a new format) helps a lot. A
4 MB file on the real A2000:

| | 512-byte blocks | 4 KB blocks |
|---|---|---|
| Write, 64 KB / 512 KB at a time | 1072 / 1365 KB/s | 1796 / 2250 KB/s |
| Read, 64 KB / 512 KB at a time | 1845 / 1988 KB/s | 2250 / 2354 KB/s |

## Partitions past 4 GB

A FastFileSystem before V43 (Kickstart 3.1 and older) wraps round to the start of
the disk past 4 GB and would overwrite the first partition. The driver doesn't
mount such partitions; `ALFTest` says so. The boot menu still lists them as mounted.

## Burning it

The card has two 27C256, one for the even bytes and one for the odd ones:

| EPROM | Files |
|---|---|
| 27C256 | `build/alfscsi-rw-even-27c256.bin`, `build/alfscsi-rw-odd-27c256.bin` |
| 27C512, such as W27C512 | `build/alfscsi-rw-even-27c512.bin`, `build/alfscsi-rw-odd-27c512.bin` |

Which socket is which is not known. Read the old chips first: the even one starts
with `D0 10 F0 C0`, the odd one with `C0 10 F0 C0`. Keep the old chips.

## Building

romcdfs is a git submodule: run `git submodule update --init` once after cloning.
`./build.sh` needs the Bebbo toolchain in `/opt/amiga`, the NDK 3.2 (`NDK=folder`)
and xdftool.

| File | |
|---|---|
| `chip.c` | The 53C94 |
| `dev.c` | The exec device |
| `boot.c`, `bootui.c` | Mounting at start-up, the boot menu |
| `rom/` | DiagArea and ROM image |
| `soft/` | `ALFLoad` with its ROM in RAM, `ALFTest`, `ALFSpeed` |
| `tests/` | Amiberry runs. Set `ALFTEST_DIR`, a scratch folder; run `mkdisk.sh` first |

## What was tested, in Amiberry

| Test | Result |
|---|---|
| Format three partitions, one across 4 GB, copy 5 files, compare on the PC (68030, 3.2 ROM) | Identical |
| ROM fitted in the card, and loaded by `ALFLoad` over the original ROM | Both start |
| Boot from the hard disk (68000), from the AmigaOS 3.2 CD (68030) | Boot |
| Every wait on the interrupt, INT2 and INT6, about 90,000 each | No errors |
| Only a CD, floppy left in, Boot in the menu (68030) | Boots the CD |
| Partition with a 24-bit Mask, memory above 16 MB (68030) | 67 write commands instead of 1831 |
| Read-only version with a write attempt | Refused, disk image unchanged |

Not tested: the ROM in real EPROMs, Kickstart 2.04/2.05, SCSI errors and bus resets in
the middle of a transfer, several hard disks at once, tape and other devices.

## Licence

GPL-3.0-or-later, see [LICENSE](LICENSE). Based on
[mastercard.device](https://github.com/fboldog/mtec-mastercard). romcdfs is
BSD-2-Clause. The card's original driver was studied for how the hardware works;
none of its code is used.
