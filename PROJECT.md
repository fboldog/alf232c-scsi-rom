# ALF 232C boot ROM analysis

Elaborate Bytes / BSC A.L.F. 3, two-ROM version. Zorro II, NCR 53C94.

Everything below was read from the card's own ROM, `dump/board0.rom`, unless marked
**[ref]** (hardware database, WinUAE) or **[guess]**. Nothing was tested on the card;
the start-up was run in Amiberry.

**A new driver and boot ROM for this card is in [ALFDevice](ALFDevice).**

`dump/`, `eprom/` and `decompiled/` are not in the repository, because the code in them
is copyrighted. The tools below make the last two from your own dump.

## The dump is good

- 32,768 bytes from `$E90000`; the last used byte is at `$506B`, the rest is `$FF`.
- The ROM stores two checksums for each of its first three modules. All six are right
  (`tools/check_rom.py`). They cover `$1F4`-`$171F`, `$1770`-`$298F` and
  `$29EC`-`$32F3`. The login screen and the shared helpers after that have none.
- `ALF.device` matches BSC's disk version of 2.13: of 5,504 bytes compared, 44 differ,
  in places that hold addresses, branch distances to moved helpers, and checksums.
- The driver pointers in the two older RAM dumps all land on the right code here.

`alf-device.rom` and `softscsi-c9xae9-device.rom` are copies of RAM, not of the ROM.

**Never dump this card with `LEN=10000`.** It froze the A2000. The upper half holds the
53C94 and its data port, see the hardware map.

## Contents

| Offset | Part | Version |
|---|---|---|
| `$0000` | Autoconfig data: manufacturer 2049, product 3, 64 KB, boot ROM | |
| `$0080` | Boot area | |
| `$00CE` | `ALF3`, starts the parts below | 3.3 (22 Jul 1990) |
| `$01A8` | `ALF.device`, disk commands | 2.13 (09 Jul 1990) |
| `$1724` | `SoftSCSI_C9XA.device`, SCSI driver | 3.3 (23 Jul 1990) |
| `$29A2` | `MountALF`, mounts partitions | 2.10 (09 Jul 1990) |
| `$32F4` | `LogIn`, login screen | 2.10 (10 Jul 1990) |
| `$4B5A` | Shared helpers: LoadSeg, ports, I/O requests | |

## Start-up

1. `SoftSCSI` finds the board and names itself after its address: at `$E90000` it is
   `SoftSCSI_C9XAE9.device`. It sets up the chip.
2. `ALF.device` starts on top of it.
3. The login screen may appear, see below.
4. `MountALF` tries every ID (0-7), LUN (0-7) and board (0-7), and mounts what it finds.

**A missing drive at ID 0 costs about 24 s at power-on.** In Amiberry with this ROM the
boot took 5.8 s with the disk at ID 0 and 29.1 s at ID 3. For the first drive it
tries, SoftSCSI repeats the selection for up to 1,200 screen refreshes (24 s PAL, 20 s
NTSC), so the drive can spin up. Later IDs don't wait. The scan starts at ID 0; in the
RAM dumps the disk was at ID 3. Putting the boot drive at ID 0 should avoid the wait.

## Partitions (`MountALF`)

- Reads the RDB from block 0 only, not blocks 0-15.
- Loads file systems from the RDB, but only if that DosType isn't known yet. It
  doesn't compare versions, so a newer file system on the disk is ignored if
  Kickstart or an earlier disk already supplied one.
- A partition is skipped if its DosType has no file system, or its name is in use.
- Works before DOS starts, so it can boot from hard disk with Kickstart 1.3.
- Ignores the RDB's "last disk" and "last LUN" flags: it always scans everything.

## Login screen (`LogIn`)

Jumpers (bits 6-7 of `$E9A000`) choose when it appears:

| Bits | Login screen |
|---|---|
| 00 | never |
| 01 | at every boot |
| 10 | only while F1 is held |
| 11 | at power-on, or with F1; not after a reset |

- It asks for an owner name of up to 8 characters. The name survives a reset.
- Partitions can carry an owner name (partition block offset `$44`, flag 4). If the
  name matches, the partition gets 5 more boot priority and its own device flags. If
  not, it's hidden when flag 8 is set, otherwise mounted normally.
- `DISABLE HARDDISK` mounts nothing.
- **It isn't real protection:** the disk isn't encrypted, and the name is stored as
  plain text in the partition block.
- The names `OLLI`, `ANDI` and `SONYA` show greetings.

## SCSI driver (`SoftSCSI` 3.3)

- One queue per unit. Disconnect/reselect if its jumper is on.
- Asynchronous only: it never writes the sync registers and rejects those messages.
- Chip set up for a clock of about 25 MHz [guess, from the timeout values], a 250 ms
  selection timeout and slow cable mode.
- Automatic REQUEST SENSE. Full-screen alerts for bus and phase errors.
- 512-byte blocks move through the data port with unrolled `MOVEM` loops. A transfer
  that isn't a multiple of 512 bytes goes byte by byte, all of it, so it's slow.

**Weak points**
- The block loops don't check that the buffer address is even. An odd address with a
  multiple of 512 bytes gives an address error on a 68000.
- They don't check that data is ready either; the hardware must hold the CPU. If a
  drive sends less than a full 512-byte block, the machine probably freezes [guess].
- `AbortIO` does nothing.

## Disk commands (`ALF.device` 2.13)

- Read, write, format, seek, motor, start/stop, reset, `HD_SCSICMD`, disk change.
- Removable disks are checked every 5 s. Drives are parked after the RDB's
  `AutoParkSeconds`.

**Limits and bugs**
- **Only the first 1 GB works.** Offsets or lengths with bit 30 or 31 set return
  `IOERR_BADLENGTH`. No TD64 or NSD. `HD_SCSICMD` isn't limited here.
- **`TD_RAWREAD`/`TD_RAWWRITE` corrupt memory.** They copy a joke text to the caller's
  buffer, then store its length at absolute address `$20`, a 68000 exception vector
  (`move.l a1,($20).w` at `$E90FBC`).
- `TD_GETNUMTRACKS` is wrong for disks above about 184 MB.
- More than 32 MB in one request fails.
- Block commands work only on device types 0 and 7. CD-ROM and tape need `HD_SCSICMD`.

## Hardware map

| Address | Function |
|---|---|
| `$E90000`-`$E97FFF` | ROM, 16 bits wide |
| `$E98000` | 53C94 registers, one every 2 bytes |
| `$E9A000` | jumpers: 0-2 card's SCSI ID, 3 LUNs on, 4 parity, 5 disconnect, 6-7 login |
| `$E9A001` | read: bit 0 interrupt pending [ref], bit 1 INT2 (1) or INT6 (0). Write bit 0: interrupt enable |
| `$E9DFCC`-`$E9DFFF` | data port as the driver uses it; `$E9D000` up [ref] |

The CPU moves the data; there is no DMA. The driver reads the data port without
checking whether data is ready, so the card itself must make the CPU wait. A read with
no transfer running would then wait forever, which fits the `LEN=10000` freeze [guess].

## Replacement chips

The card has two ST M27C256B (32 KB each). Only half of each is visible to the Amiga.
`eprom/` has images made from the dump: `even-*` for the chip on D8-D15, `odd-*` for the
one on D0-D7. The visible 16 KB is repeated to fill the chip, so the level of the upper
address pins doesn't matter.

- `*-27c256.bin` for a 32 KB chip, `*-27c512.bin` for a W27C512.
- Which socket is even isn't known. Read the original chips in a programmer and compare.
  That also shows what is in the invisible halves. Keep the originals.

## Files

| Path | |
|---|---|
| `decompiled/alf232c-rom.c`, `.asm` | The whole ROM at the card's addresses. The `.asm` is the reliable one |
| `decompiled/alf.device-2.13.*`, `softscsi-oktagonc9x-3.15.*` | From BSC's disk, only for comparison |
| `tools/check_rom.py` | Checks a ROM dump, `--split DIR` makes the chip images |
| `tools/analyze_dump.py` | Decodes the two RAM files |
| `tools/ghidra/decompile.sh` | Rebuilds `decompiled/` (Ghidra, Bebbo binutils, NDK 3.2) |

In the C, `unaff_A2` and similar are registers passed in from the caller. Pointers in
the ROM's driver tags are offsets from the start of the ROM.

The code is BSC / Elaborate Bytes' copyright; don't publish it.

## Sources

- Install disk: https://amiga.resource.cx/install/Oktagon-13.dms, SHA-256
  `81b8f2bfff2d06db21d413ae39cfea0b11b0548870328eb9a856f19ebd744fa2`. It also has
  Elaborate Bytes' developer docs, in `ALF2/developer`.
- Card and jumpers: https://amiga.resource.cx/exp/alf3
- Register map: WinUAE, `ncr9x_scsi.cpp`, the `ncr_alf3` parts.
