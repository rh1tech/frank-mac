<a href="https://frank2350.com/"><img src="https://raw.githubusercontent.com/rh1tech/frank/master/.github/frank-banner.svg" alt="FRANK: small boards that run old computers and consoles. frank2350.com, rh1.tech, by Mikhail Matveev" width="100%"></a>

<p align="center"><a href="https://frank2350.com/"><b>frank2350.com</b></a> · <a href="https://frank2350.com/firmware">All firmware</a> · <a href="https://rh1.tech/">rh1.tech</a></p>

# frank-mac

Classic Macintosh emulator for RP2350 boards: the Macintosh 128K, 512K,
512Ke, Plus, SE, Classic, II and IIx, from System 1.1 to System 7.5.5, on
HDMI (HSTX, or PIO on the boards whose HDMI pins HSTX cannot reach) at up to
1024x768, with sound over HDMI or the board's own DAC, a USB keyboard and
mouse, and disk images on a microSD card. The emulation is
[Mini vMac](https://www.gryphel.com/c/minivmac/) 37.03 by Paul C. Pratt and
contributors; the board code is [frank-sdk](https://github.com/rh1tech/frank-sdk).

| Board | Image | Video | Sound | USB keyboard/mouse | Tested |
|---|---|---|---|---|---|
| FRANK M2 (Murmulator 2.0) | `m2_frank-mac_A_BB.uf2` | HDMI (HSTX) | HDMI, TDA1387 I2S DAC, PWM | native port | yes |
| FRANK M2, PIO HDMI | `m2_frank-mac-pio_A_BB.uf2` | HDMI (PIO), 640x480 | HDMI, TDA1387 I2S DAC, PWM | native port | yes |
| FRANK Next rev A (the master) | `na_frank-mac_A_BB.uf2` | HDMI (HSTX) | HDMI, TLV320 codec | native port (its hub) | built, not run |
| FRANK Next rev B (the master) | `nb_frank-mac_A_BB.uf2` | HDMI (HSTX) | HDMI, TLV320 codec | native port (its hub) | built, not run |
| Olimex RP2350pc | `ol_frank-mac_A_BB.uf2` | HDMI (HSTX) | HDMI, ES8311 codec | native port (its hub) | built, not run |
| FRANK Nano | `fn_frank-mac_A_BB.uf2` | HDMI (HSTX) | HDMI | PIO-USB | built, not run |
| FRANK Z0 | `fz_frank-mac_A_BB.uf2` | HDMI (HSTX) | HDMI, TLV320 codec, or a PCM5122 HAT | PIO-USB | built, not run |
| Adafruit Fruit Jam | `af_frank-mac_A_BB.uf2` | HDMI (HSTX) | HDMI, TLV320 codec | PIO-USB (the USB-A socket) | built, not run |
| Olimex PICO-PC, Pico 2 | `op_frank-mac_A_BB.uf2` | HDMI (HSTX) | HDMI, PWM | native port | built, not run |
| Waveshare RP2350-PiZero | `z0_frank-mac_A_BB.uf2` | HDMI (PIO), 640x480 | HDMI, an I2S module, or a PCM5122 HAT | both ports (native and PIO-USB) | yes |
| Murmulator 1, Pico 2 | `m1_frank-mac_A_BB.uf2` | HDMI (PIO), 640x480 | HDMI, TDA1387 I2S DAC, PWM | native port | built, not run |
| Pimoroni Pico DV Demo Base, Pico Plus 2 | `dv_frank-mac_A_BB.uf2` | HDMI (PIO), 640x480 | HDMI, PCM5100A I2S DAC | native port | built, not run |

Every board needs 8 MB of PSRAM (the Mac's RAM): a Pico 2 needs a PSRAM chip
on the board's pads or a Pico Plus 2 in the socket. On PIO HDMI the picture is 640x480: the 800x600 and
1024x768 Macs are left out there (the machine list shows why).

![Welcome screen](screenshots/welcome.png)
![Macintosh Plus, System 6.0.8](screenshots/plus.png)
![Macintosh II in 256 colours](screenshots/macii.png)
![Settings (F12)](screenshots/settings.png)
![A pop-up menu](screenshots/popup.png)
![Clocks](screenshots/clocks.png)
![Disks (F11)](screenshots/disks.png)
![Choose a Macintosh](screenshots/machines.png)

The exact frames from the board (the M2), taken over its console
(`tools/shot.py`: the Mac's screen with the menus on it; the 512x342 ones at
2x); the welcome screen from `tools/ui_render.c`, the same drawing on the
desktop.

| | |
|---|---|
| CPU | RP2350 at 504 MHz (1.65 V), both cores: core 0 the Mac, core 1 the picture |
| Memory | 520 KB SRAM (the running machine's 68k core and the Mac's screen), 8 MB PSRAM (the Mac's RAM, the disk cache), 16 MB flash; PSRAM at the board's own speed (168 MHz on the M2), flash at 126 MHz by default (F12, Clocks) |
| Video | HDMI: 640x480@60, 800x600@72, 1024x768@49 (HSTX); 640x480@60 (PIO); plain DVI by default, HDMI with its sound when the sound goes there |
| Sound | the Mac's 22254.5 Hz, resampled to 44.1 kHz: HDMI, the board's I2S DAC or codec, or PWM |
| Input | USB keyboard and mouse (a hub works); a PS/2 keyboard on the boards with the port |
| Storage | microSD, FAT32 or exFAT: the ROMs, the disk images, the settings |

## The machines

One firmware holds all of them; F12 > Machine picks one (the board restarts
into it).

| Machine | CPU | RAM | Screen | Systems |
|---|---|---|---|---|
| Macintosh 128K | 68000 | 128 KB | 512x342 | System 1.0 - 3.2 |
| Macintosh 512K | 68000 | 512 KB | 512x342 | System 1.0 - 4.1 |
| Macintosh 512Ke | 68000 | 512 KB | 512x342 | System 1.1 - 6.0.8 |
| Macintosh Plus | 68000 | 1 MB, 4 MB | 512x342 | System 1.1 - 7.5.5 |
| Macintosh Plus, large screen | 68000 | 4 MB | 640x480, 800x600, 1024x768 | System 3.0 - 7.5.5 |
| Macintosh SE | 68000 | 4 MB | 512x342, 1024x768 | System 2.0 - 7.5.5 |
| Macintosh SE FDHD | 68000 | 4 MB | 512x342 (1.44 MB floppies) | System 6.0.3 - 7.5.5 |
| Macintosh Classic | 68000 | 4 MB | 512x342 | System 6.0.3 - 7.5.5 |
| Macintosh II | 68020 + 68881 | 5 MB | 512x384 (the 12" RGB) and 640x480 in 256 colours, 800x600 in 16, 1024x768 in 4 | System 4.1 - 7.5.5 |
| Macintosh IIx | 68030 (as a 68020) + FPU | 5 MB | 640x480 in 256 colours | System 6.0.2 - 7.5.5 |

The 512x342 and 512x384 screens are shown doubled on 1024x768 (512x342 also
1:1 on 640x480: F12 > Screen). Each machine's parameter RAM (the Control
Panel's settings, the startup disk, the colour depth) is kept on the card,
and its clock goes on from where it was (the boards have no battery clock: it
starts at the firmware's build date). The colour Macs switch between their
colours and black and white in the Monitors control panel. Every machine was
run to the Finder on the M2.

Measured on the M2 at 504 MHz, at the speed "as fast as it goes", against the
real machine:

| | |
|---|---|
| Plus, SE, Classic (68000, 7.8 MHz) | 12x |
| Macintosh II (68020, 16 MHz), 256 colours | 3.3x to 4x |
| at 1x | the 68000 Macs use a small part of the CPU, the II under a third |

Speedometer 3.23 on the Macintosh II rates it 23 (a Mac Classic is 1). Above
1x the Mac's clock and sound keep real time; only its processor runs faster.
The default is 8x, as in Mini vMac.

## Installing

1. Put the ROMs in `/mac/roms/` on the card (any file names: they are found
   by their checksums) and disk images in `/mac/disks/`.
2. Flash your board's `<board>_frank-mac_A_BB.uf2`: hold BOOTSEL, plug in,
   copy the UF2 to the drive.
3. At the first start the board picks a machine whose ROM is there (or asks)
   and a disk for it: `/mac/disks/System6.0.8.dsk` on the Plus, SE and
   Classic, `/mac/disks/System7.5.5.dsk` on the IIs, `/mac/disks/System1.1/System 1.1 Disk.img`
   on the 128K and 512K (the first of its list that is on the card).

```
/mac/roms/           the ROMs
/mac/disks/          disk images: .dsk .img .image .hfv .hda, raw or DiskCopy 4.2
/mac/frank-mac.cfg   the settings (written by the firmware)
/mac/pram/           each machine's parameter RAM and clock (written by the firmware)
```

| ROM | Checksum | For |
|---|---|---|
| Macintosh 128K / 512K | 28BA61CE, 28BA4E50 | 128K, 512K |
| Macintosh Plus (v1, v2, v3) | 4D1EEEE1, 4D1EEAE1, 4D1F8172 | 512Ke, Plus |
| Macintosh SE | B2E362A8 | SE |
| Macintosh SE FDHD | B306E171 | SE FDHD |
| Macintosh Classic | A49F9914 | Classic |
| Macintosh II (v1, v2) | 97851DB6, 9779D2C4 | II |
| Macintosh IIx | 97221136 | IIx |

Apple's ROMs and system software are not included. The disks are mounted as
Mini vMac mounts them (its replacement floppy driver): up to six, floppies
and hard disks of any size. Written sectors are kept in PSRAM and go to the
card a second after the last write. A disk leaves the Mac as on a real one:
drag it to the Trash (or Cmd-E).

## The menus

The menus are drawn as the Mac's own windows, over the Mac's screen (which
waits while one is open), in frank-mac's own font after the classic Mac's
system font. The keyboard drives them (the arrows, Enter, Esc, Tab), and so
does the mouse: a click chooses, a pop-up opens its menu, a double click in
a list opens or inserts, the scroll bars and the wheel scroll.

**Settings (F12)**: Machine (the model, the speed, the interrupt and reset
switches, Zap PRAM), Sound (the output, the volume), Keyboard (the PC
layout, Alt as Command and Win as Option, or the Mac layout), Mouse (its
speed, inverted axes), Screen (the 512x342 screens doubled or 1:1), Clocks,
Disks, About. They are kept in `/mac/frank-mac.cfg`.

**Clocks**: the CPU (378 or 504 MHz), the PSRAM's and the flash's
(66 to 126 MHz, the PSRAM up to the board's tuned top), 504 / the board's own / 126 by
default, from the next start ("Restart with These"). The image starts at
504 / 66 / 66 and takes them once the settings are read; a start that hangs
with them, or whose PSRAM fails a test, comes back at the defaults.

**Sound and the picture**: the sound goes to the board's own output by
default (its DAC, codec or PWM; HDMI on the FRANK Nano, which has none), and
the picture is then plain DVI, which every monitor shows. With the sound on
HDMI the picture is HDMI, with the sound in it.

**Del held at power-on** brings plain DVI back and every setting to its
default (the sound on the board's output, the speed, the volume, the
keyboard, the mouse, the screen, the default clocks from the next
start), saved; the machine and its disks stay.

**A machine that cannot start** on the board (not enough memory for its
screen) opens the list of machines after the message, to choose another.

**Zap PRAM and Restart** clears the Mac's own parameter RAM, as
Cmd-Option-P-R does on a real one: the start-up disk, the sound's volume,
the desktop's pattern, the mouse and keyboard speeds set in the Mac's
control panels. frank-mac's settings and the disks stay.

**Disks (F11)**: the card's `/mac/disks`, as the Mac's file dialog shows it.
Enter (or a double click) inserts a disk into the running Mac, Space marks it
to be inserted at power-on, Backspace goes up a folder.

## Building

Needs the Pico SDK 2.2.0 (`~/pico/pico-sdk` or `PICO_SDK_PATH`), the Arm GNU
toolchain 14, CMake, Ninja and Python 3.

```
git clone --recursive https://github.com/rh1tech/frank-mac
./build.sh M2 -hid     # the image to use: build-m2-hid/m2_frank-mac-hid.uf2
./build.sh M2          # the bench image: the USB console in place of the keyboard
./build.sh M2 -pio     # PIO HDMI on an HSTX board
./build.sh FN -hid     # any board: M2 NA NB OL FN FZ AF OP M1 DV Z0
./build.sh HOST        # the same machines in an SDL2 window on the desktop
./release.sh [A.BB]    # the release images of every board in release/
```

The board code is [frank-sdk](https://github.com/rh1tech/frank-sdk) (the
`frank-sdk` submodule; `FRANK_SDK=<dir>` builds against another checkout).
`tools/gen_cfg.sh` writes each machine's Mini vMac configuration
(`src/cfg/<machine>/`) with Mini vMac's own setup tool; `tools/gen_macart.py`
the menus' font, icons and the welcome screen's wordmark (`src/board/macart.c`).

## Development and testing

The bench image has a console on the native USB (CDC). It reboots into
BOOTSEL on `~BOOT~`, so `./flash.sh` reflashes it with nobody at the board.
It takes the keyboard and mouse from the console:

| | |
|---|---|
| `key NAME`, `key cmd+o`, `type TEXT` | keys (HID names or codes) |
| `mouse DX DY`, `mouse at X Y`, `mouse click`, `mouse dclick` | the mouse (in a menu, its window's coordinates) |
| `menu [disk]` | opens the settings or the disks |
| `stat` | the machine, its speed, the sound, the disks, memory, stacks |
| `machine [ID]`, `set speed\|sound\|screen\|cpu\|psram\|flash\|diskN VALUE` | the settings, from the console |
| `shot` | the frame as shown (`tools/shot.py OUT.png [--x2]`) |
| `mount PATH`, `reset` | a disk into the Mac, the reset switch |

`tools/ui_render.c` draws every menu screen on the desktop (PBM files), from
the same code as the board.

## How it works

- **The machines.** Each is Mini vMac compiled for that model, RAM and
  screen, its symbols made local after a partial link (`tools/mv_link.py`),
  so seventeen copies live in one image. The running machine's 68k core,
  tables and data are copied at start into one SRAM window shared by all (a
  linker overlay, frank-sdk's `frank_post_data.ld`): the core runs from SRAM.
- **Memory.** The Mac's RAM and the 68k decode table are in PSRAM; the
  screen is in SRAM: the compact Macs' through Mini vMac's frame compare, the
  video card's memory mapped straight to SRAM (the rest of it in PSRAM).
- **Video.** Core 1 sends the picture: frank-sdk's `psx_video` (HSTX) or
  `hdmi_pio` (PIO, 640x480 of palette numbers), each line expanded from 1, 2,
  4 or 8 bits a pixel through a table in the line interrupt.
- **Menus.** A 1-bit picture (`src/board/macgfx.c`, `ui_draw.c`) drawn on a
  canvas in PSRAM, copied into SRAM at a vertical blank and laid over the
  Mac's screen by the line interrupt, a nibble at a time; the pointer drawn
  on it.
- **Sound.** The Mac's 22254.5 Hz is resampled to 44.1 kHz for frank_audio.

Changes to Mini vMac are marked `frank-mac` in `third_party/minivmac`: the
video memory split between SRAM and PSRAM (GLOBGLUE.c, SCRNEMDV.c,
VIDEMDEV.c), the decode cache (MINEM68K.c), the speed counter (PROGMAIN.c).

## Credits

The Macintosh
- **Apple Computer**: the Macintosh (1984) and its system software

The emulator
- **Paul C. Pratt** and the contributors (Philip Cummins, Richard F.
  Bannister, Bernd Schmidt and others):
  [Mini vMac](https://www.gryphel.com/c/minivmac/) 37.03

Libraries and drivers
- **Raspberry Pi Ltd**: the [Pico SDK](https://github.com/raspberrypi/pico-sdk)
- [frank-sdk](https://github.com/rh1tech/frank-sdk): the board code (clocks,
  PSRAM, the console, recovery, HDMI and HDMI's sound, I2S and the codecs,
  the microSD, USB and PIO-USB input); its own credits are in its README

RP2350 port
- **Mikhail Matveev** ([rh1.tech](https://rh1.tech), xtreme@rh1.tech): the
  port to RP2350, the menus, the welcome screen, the font and icons, and the
  board code. Sister ports:
  [frank-diablo](https://github.com/rh1tech/frank-diablo),
  [frank-neogeo](https://github.com/rh1tech/frank-neogeo),
  [frank-genesis](https://github.com/rh1tech/frank-genesis).

## Licence

GPL-2.0 (Mini vMac's): see `LICENSE`. Copyright (c) 2026 Mikhail Matveev
<xtreme@rh1.tech>; Mini vMac (c) Paul C. Pratt, Philip Cummins, Richard F.
Bannister, Bernd Schmidt and contributors. The menus' font and icons are
frank-mac's own, drawn after the classic Mac's; the welcome screen's
wordmark is set in Hoefler Text. `frank-sdk` (the submodule) is MIT; its
third-party code keeps its own licences, listed in its LICENSE. Apple's ROMs
and system software are not included.
