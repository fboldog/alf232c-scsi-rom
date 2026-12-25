# Modern boot ROM and driver for the ALF 232C SCSI card

`alfscsi.device` replaces the ROM of the BSC / Elaborate Bytes **A.L.F. 3 (ALF 232C)**,
a Zorro II SCSI card for the Amiga with an NCR 53C94. You can try it from a floppy
first, without changing anything on the card.

![The boot menu, in Amiberry: a disk with three partitions and the AmigaOS 3.2 CD](images/bootmenu.png)

## Features

- **Large disks:** the original driver reaches only the first 1 GB. This one uses the
  whole disk, also past 4 GB (TD64, NSD and ETD commands).
- **Boots from hard disk and from CD.** A CD file system is in the ROM, so AmigaOS 3.2
  installs straight from its CD.
- **Boot menu:** hold the right mouse button during a restart. It shows the connected
  devices, their partitions and the state of the card, and you choose what to boot.
- **Works with a BlueSCSI v2** and with a real CD-ROM drive.
- **Fast with memory above 16 MB:** a partition's `Mask` setting no longer slows it down.
- **Test tools:** `ALFTest` checks that reads are correct, `ALFSpeed` measures the speed.

It needs Kickstart 2.04 or later. Disks past 4 GB also need a file system that supports
them, such as the FastFileSystem of AmigaOS 3.1.4 or 3.2.

## Current state

**Version 0.3 works from the floppy on a real A2000. It has not been tried from real
EPROMs yet.** Keep a backup of your disks.

| Tested on an A2000 with a 68030, Kickstart 3.2 and a BlueSCSI v2 | |
|---|---|
| Booting the AmigaOS 3.2 CD, also from the boot menu | works |
| Installing AmigaOS 3.2 on the hard disk and booting from it | works |
| Copying 662 MB to the disk, 123 MB of it past 4 GB | all 735 files identical |
| The new ROM in real EPROMs | not tested |
| Kickstart 2.04 and 2.05 | not tested |
| Several hard disks at once, tape and other devices | not tested |

Not supported: disconnection, synchronous transfer, and more than one command at a time.
If a device stops in the middle of a transfer, the Amiga can freeze: the card has no DMA
and holds the CPU until the data arrives.

## Speed

Measured with `ALFSpeed` on the same A2000:

| | |
|---|---|
| Reading directly from the disk or CD | 2.4-2.5 MB/s |
| Reading a 4 MB file from the hard disk | 2.3-2.4 MB/s |
| Writing a 4 MB file to the hard disk | 1.8-2.3 MB/s |

The CPU moves all the data over Zorro II, so this is close to what the card can do.

**Tip:** the file results are with a file system block size of 4096 bytes, set in
HDToolBox. With the usual 512 bytes, writing reached only 1.1-1.4 MB/s and reading
1.8-2.0 MB/s. Changing it means formatting the partition again, which erases it.

## Trying it

There are no ready-made downloads yet, so you have to [build it](ALFDevice/README.md#building):

```sh
git clone --recurse-submodules https://github.com/fboldog/alf232c-scsi-rom.git
cd alf232c-scsi-rom/ALFDevice
./build.sh
```

1. Start the Amiga from `build/ALFBoot-ro.adf`. This version can't write to your disks.
2. It loads the new ROM into memory, restarts and checks the devices. The last line
   should be `RESULT: OK`.
3. If that works, use `build/ALFBoot-rw.adf`, first with a disk you can afford to lose.

Switching the Amiga off brings the card's own ROM back. The
[driver's README](ALFDevice/README.md) has the details, and the files for
[burning EPROMs](ALFDevice/README.md#burning-it).

## More

| | |
|---|---|
| [ALFDevice](ALFDevice/README.md) | The driver, its tools and tests |
| [PROJECT.md](PROJECT.md) | How the card and its original ROM work |
| [logs](logs) | Results from the real A2000 |

## Licence

The driver is GPL-3.0-or-later, see [LICENSE](ALFDevice/LICENSE). romcdfs is
BSD-2-Clause. The original ROM is copyrighted and not included.

## References

- [mtec-mastercard](https://github.com/fboldog/mtec-mastercard): This driver and its boot menu are based on it (similar SCSI chips).
- [romcdfs](https://github.com/lainejones/romcdfs) by Ferenc Boldog and Laine Jones, with parts
  from Stefan Reinauer's ODFileSystem: the small CD file system in the ROM, which makes
  booting from a CD possible.
