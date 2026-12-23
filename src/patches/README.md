# BMAmiga Patches

## Circle

The following patches are applied by `make_all.sh`, in this order, while
preparing the Circle dependency. They carry changes that are not part of the
checked-out upstream revision. `make_all.sh --skip-patches` (and
`build_sdcard.sh --skip-patches`) leave Circle as it is.

Patches are applied to the submodule revisions pinned by circle-stdlib v21
(Circle 51.1.1, tag `Step51.1.1`), the same revisions BMC64 uses.

| Patch | Description |
| --- | --- |
| `circle_bolt_keyboard_patch.diff` | Adds Logitech Bolt keyboard receiver support (from BMC64). |
| `circle_jit_exec_patch.diff` | Leaves normal memory after the kernel's code executable (Circle sets `PXN` on all of it in `lib/translationtable64.cpp`), so that Amiberry's JIT can run the code it compiles into the heap; device and coherent (DMA) memory stay never executable. Circle already clears `SCTLR_EL1.WXN`. |
| `circle_linux_bug_patch.diff` | Turns off `BUG_ON`. Circle's Linux emulation, which VCHIQ uses for the display and sound, asserts with `BUG_ON` that it only runs on core 0; BMAmiga calls it from core 1, where the emulator runs (as BMC64 does with VICE). Without it the Pi halts with `mutex.cpp(9): assertion failed`. From BMC64's `circle_patch.diff`. |
| `circle_dma_cyclic_patch.diff` | Which of the two sound buffers the DMA has finished is read from the DMA channel (`lib/dmachannel.cpp`), not counted by interrupts: when one came so late that two buffers were done, the count was off by one, and the HDMI sound (`src/av/hdmisound.cpp`) refilled the buffer being played. Circle's 5b605c8 (develop, November 2026). |
| `circle_fatfs_fastseek_patch.diff` | Turns on FatFs's fast seek (`FF_USE_FASTSEEK` in `addon/fatfs/ffconf.h`), for `newlib_fastseek_patch.diff`. It changes FatFs's `FIL`, so circle-newlib must be built with it too (`make_all.sh` builds both). From BMNeXT. |
| `circle_fatfs_exfat_patch.diff` | Turns on FatFs's exFAT (`FF_FS_EXFAT` in `addon/fatfs/ffconf.h`), and makes its `SD2:` volume the SD card's second partition (`emmc1-2`, which Circle's partition manager makes) rather than a second SD controller (`emmc2`) in `addon/fatfs/diskio.cpp`: a card with a FAT32 partition for the Pi and BMAmiga and an exFAT one for disk images over 4 GB. File sizes are then 64 bits (`FSIZE_t`), which `newlib_seek64_patch.diff` needs past 4 GB. It changes FatFs's structures, so circle-newlib must be built with it too. |
| `circle_fatfs_sectorcache_patch.diff` | A 4 MB cache of single sectors in FatFs's `addon/fatfs/diskio.cpp` (how FatFs reads directories and the FAT), write-through, from the heap when first used; reads of up to 16 KB (a hard disk image's) are kept in it too; and counts and times of the card's reads and writes (`fatfs_disk_stats()`), which the log's `card:` line shows. Amiberry's folder drives look names up all the time, each one reading the same directory's sectors from the card again. |
| `circle_fatfs_utf8_patch.diff` | File names in UTF-8 on FatFs's API (`FF_LFN_UNICODE` 2 in `addon/fatfs/ffconf.h`, not code page 850): Amiberry gives and expects UTF-8 (the Amiga's Latin-1 converted), so a name with ä, é or ß was stored as two code page characters, garbled for a Mac or PC, and a name made on a Mac came back to Amiberry as no UTF-8 at all. |
| `circle_property_tags_lock_patch.diff` | Holds the firmware request page (`CBcmPropertyTags`, `lib/bcmpropertytags.cpp`) with a spinlock for the whole request: only the mailbox was locked, so with the Pi 5's fan reading the temperature on core 0 while another core asked for something else, an answer could reach the wrong core. From BMDOS; in Circle's develop branch since November 2026 (PR #774), so it can go when Circle is updated. |
| `circle_sysconfig_patch.diff` | Enables multi-core support and the USB FIQ in `sysconfig.h`. From BMC64's `circle_patch.diff`. Also saves the floating point registers on interrupts on the Pi Zero, as Circle already does on the Pi 2 and later with GCC 12 or newer; on its one core, interrupts would otherwise clobber the emulator's (BMC64's Pi Zero build does the same). |
| `circle_tcp_receive_window_patch.diff` | Adds `CTCPConnection::SetReceiveWindow()`, which sets the TCP receive window, in segments, for connections opened after it (1 to 44; Circle's default is 10). BMAmiga uses 10 on Ethernet and 44 (64,240 bytes, the largest that fits without window scaling) on Wi-Fi, for faster web UI uploads. From BMC64. |
| `circle_usb_idle_device_patch.diff` | A USB device Circle has no driver for stays enumerated, unconfigured, until it is unplugged. It was deleted, which freed its address while it still answered there, so the next device could get the same one. Circle's 2b3062e (#710, develop, September 2026). |
| `circle_usb_mouse_usage_page_patch.diff` | Circle's USB mouse driver reads the mouse's report layout from its HID report descriptor, but took usages 1 (Pointer) and 2 (Mouse), and X, Y and Wheel, from any usage page. A receiver that puts a vendor-specific collection with those usage numbers before the real mouse (the Geezer 2.4G set, `1ea7:0066`) was then read as a 14-byte report when the mouse sends 7, and every report was dropped: the mouse was found but didn't move. Now only usages on the Generic Desktop page count, a report must have the mouse's report ID, and the report layout starts cleared (as upstream Circle's fix 0ca3147 does). Tried with that set (issue #3), its mouse still didn't move, so there is something else too. |
| `circle_usb_xhci_transfer_patch.diff` | A transfer that can't be started (the device was just unplugged) no longer leaves its endpoint marked busy, on which the next transfer or the device's removal stopped the kernel with an assertion (Pi 4 and 5). Circle's 831acde (#729, develop, November 2026). |
| `circle_tls_patch.diff` | Puts the thread-local `.tbss` section right after `.tdata` in Circle's linker script (`circle.ld`), before `.bss`: the linker refuses TLS sections with another between them. Circle has no thread-local variables; Amiberry has, and `src/port/circle/tls.c` gives them their block. |

## circle-newlib

Applied by `make_all.sh` after Circle's, to circle-newlib (Circle's C
library), reset first in the same way.

| Patch | Description |
| --- | --- |
| `newlib_fastseek_patch.diff` | Fast seek for files of 1 MB or more opened as they are (disk images): their cluster map is made when they are opened, so a seek back no longer follows the cluster chain from the file's start, a read from the SD card for every 128 clusters (hundreds a seek in a big image). A file in fast seek mode can't grow, so the map is let go before a write or seek past its end, and before truncating. From BMNeXT. |
| `newlib_fread_patch.diff` | `fread()` of more than the file's buffer (1 KB) reads straight into the caller's memory, in one read, instead of through the buffer 1 KB at a time: Amiberry reads hard disk images 16 KB at a time, which was 16 reads of the card, one after another. |
| `newlib_open_files_patch.diff` | Raises circle-newlib's open files from 20 to 128 and open directories from 20 to 64, and widens its `fd_set` from one 32-bit `int` to 128 bits (`FD_SETSIZE` 128) so `select()` still covers every file. A CD image with a `.cue` keeps every track's file open (Battle Chess has 20), and a folder drive has a file open for each one the Amiga has, and a directory for each it is reading: AmiKit, after some minutes of use, had more than 32 open and then failed to open its MUI images, fonts and music ("Too many open files"). |
| `newlib_paths_patch.diff` | A path whose folder doesn't exist (FatFs's `FR_NO_PATH`) is `ENOENT`, as POSIX has it, in `open()`, `stat()`, `unlink()` and `truncate()`, not `ENOTDIR`. With `ENOTDIR`, C++'s `std::filesystem::create_directories()` gave up instead of making the folder, so Amiberry never made `saves/NVRAM` (the CD32's saved games) and its other folders. |
| `newlib_seek64_patch.diff` | 64-bit file positions in `lseek()` (`CGlueIO::LSeek()` and `_lseek()` took and gave an `int`, so a disk image's data past 2 GB couldn't be reached though FAT32's files go to 4 GB). A position past what FatFs can hold is `EOVERFLOW`, not wrapped round. |
| `newlib_stat_time_patch.diff` | Files' dates and times in `stat()` (and `fstat()`, which calls it), from FatFs's, which it left at 0: every file on the card was from 1 January 1970, before the Amiga's 1978. AmigaOS's `AddDataTypes REFRESH` then added none of `DEVS:DataTypes`, so AmigaSYS's backdrop pictures were of an "unknown data type". FAT's time is local, as Windows and macOS read it: converted with `TZ`, which BMAmiga sets from its time zone. |
| `newlib_utime_patch.diff` | `utimes()` and `utimensat()` set a file's modification time with FatFs's `f_utime()` (they were `ENOSYS` stubs): the Amiga's `SetFileDate()` (Amiberry's `fsdb_set_file_time()`, as copying with `CLONE` or an archiver keeping dates) now changes the file's date on the card. In local time, as `newlib_stat_time_patch.diff` reads it; dates before 1980 or after 2107, which FAT can't hold, are clamped. |

Amiberry is not patched: what it needs on Circle is in `src/port/circle`.
