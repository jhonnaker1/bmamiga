# BMAmiga

BMAmiga is a bare metal Amiga emulator for the Raspberry Pi 4 and 5. It
runs [Amiberry](https://github.com/BlitterStudio/amiberry), the Amiga
emulator built on WinUAE, directly on the hardware, with no Linux
underneath, the same way [BMC64](https://github.com/randyrossi/bmc64) does
for the Commodore 64, [BMA800XL](https://github.com/aminch/bma800xl) for the
Atari 800XL and [BMCoco](https://github.com/jhonnaker1/bmcoco) for the Tandy
Color Computer.

BMAmiga is based on [BMCoco](https://github.com/jhonnaker1/bmcoco), which is
based on [BMA800XL](https://github.com/aminch/bma800xl) by Adam Minchinton,
which is based on [BMC64](https://github.com/randyrossi/bmc64) by Randy
Rossi. The emulator is replaced by Amiberry; the kernel, display, sound,
network and web UI come from those projects.

**BMAmiga is in development.** Version 0.7.1 has been run on a real
Raspberry Pi 5 with AmiKit, and 0.7.0 with AmigaSYS too. Neither has been
tried on a Pi 4 yet; the last version tried on one was 0.6.0. The [changelog](CHANGELOG.md)
says more about what was tested. See [the User Guide](docs/USER_GUIDE.md),
[Installation](docs/INSTALLATION.md) and [the other documents](docs/README.md).

## How it works

Amiberry is built as its libretro core (`third_party/amiberry/libretro`):
the emulator without its SDL3 window and its GUI, which gives its pictures
and sound and takes its input through the libretro API. Amiberry's own
`libretro/Makefile` builds it as a static library that is linked into
BMAmiga, and `src/port/platform.c` is
the "frontend" it talks to, on top of the kernel services in `src/host.h`:

- Pictures go to the display, locked to its refresh when it runs at the
  Amiga's rate (50 Hz for a PAL Amiga), with Amiberry's clock following the
  frames shown (`src/port/clock.c`).
- Sound is kept in step with the display.
- USB keyboards (Amiberry's usual PC layout: the Windows keys are the Amiga
  keys), the mouse, and gamepads or GPIO joysticks as the joystick.
- F12 opens BMAmiga's menu: floppy drives DF0: to DF3:, the model (Amiga
  500, 500+, 600, 1200, 4000, CD32, CDTV), warp (also F11), resets, video,
  sound, network, and profiles: more than one Amiga on a card. Shift+F12
  takes a screen capture.
- BMAmiga installs its own [updates](docs/UPDATER.md) from a release zip.

## ROMs

Kickstart ROMs are copyrighted, so they are not included. Copy yours into
the SD card's `roms` folder: `kick13.rom`, `kick31.rom` and so on, or Amiga
Forever's `amiga-os-*.rom` files with their `rom.key`, which Amiberry
recognises by their contents. Without any, the Amiga starts with AROS, the
free replacement Kickstart that Amiberry comes with.

## The PC simulator

```
tools/hostsim/run_tests.sh
BMAMIGA_ROMS=/path/to/roms BMAMIGA_WORKBENCH=/path/to/workbench13.adf tools/hostsim/run_tests.sh
```

The simulator builds on macOS. The first build compiles Amiberry, which
takes a few minutes. The tests
boot AROS, open the menu, choose disks and models and check the display
lock and the sound; with a Kickstart 1.3 ROM and a Workbench 1.3 disk they
boot Workbench, type at its CLI and move the mouse.

## Contributors

- [wiisoldier](https://github.com/wiisoldier): testing on a Raspberry Pi
  with AmigaSYS 2026, and the reports behind many of BMAmiga's fixes.
- retromin ([aminch](https://github.com/aminch)): BMA800XL, the bare metal
  Atari 800 emulator BMAmiga is built on, and its USB stick support and web
  UI upload fix.
- [midwan](https://github.com/midwan) (Dimitris Panokostas): Amiberry, and
  the fixes and changes to its libretro core that BMAmiga asked for.

## License

GPL 3 (see LICENSE). Amiberry is GPL 3 too; the code it and BMAmiga
include from other projects is listed in
[docs/THIRD_PARTY.md](docs/THIRD_PARTY.md), with its notices in
`sdcard/licenses`.
