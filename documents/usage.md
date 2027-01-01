# Getting started

This emulates the Commander X16. It starts in BASIC, as an X16 does.

There are two ways to run it, which behave the same :

- **The board** : the Olimex ESP32-P4-PC, with an HDMI monitor, a USB keyboard and an SD card. A mouse, gamepads and a network cable (it sets the clock) are optional.
- **The PC** : the same emulator in a window. It has only been tried on Linux.

What is different from a real one is in `limits.md`.

## What you need

- **The X16's ROM**, which isn't included : it goes in `/systems/roms/commander-x16/` on the SD card. `python3 source/scripts/getroms.py` gets it for the PC. See `roms.md`.
- For the PC : make, CMake, a C compiler, Python 3, and SDL3's development files.
- For the board : PlatformIO. The first build downloads ESP-IDF, a few GB.
- For `control.py` with the board : pyserial (`pip install pyserial`).

## Running it on the PC

```
make -C source/x16 emulator                     build it, as build/x16
build/x16 -storage mycard -load game.prg        run a program
```

`build/x16 <file>` starts a file from anywhere on the PC, and `-start <file>` one that is on the storage.

`-storage` is the directory its files are in : the current one, if not given. The options are listed by `source/x16/help.txt`. The most useful are `-load`, `-prg`, `-type`, `-c816`, `-cart` and `-sdcard`.

## Running it on the board

```
make -C source/x16 upload
```

Its files are in `/software/commander-x16` on the SD card, which it makes. Copy programs there, in a card reader or with `control.py put game.prg /software/commander-x16/`.

## Files

Device 8 is that directory, so `DOS"$`, `LOAD`, `SAVE` and `DOS"CD:` all work on it, and only it. The menu can choose another inside it. It can also be **an SD card image** instead, with CMDR-DOS itself : the menu makes an empty one, or uses one that you have.

## Keys

| | |
| --- | --- |
| Ctrl-F11 | The menu |
| Ctrl and Escape | Reset |
| Ctrl and F12 | Turbo, as fast as it can go, on or off |
| Scroll Lock | Stop, in the debugger. Again : run |

Everything else is the X16's.

## The menu

The X16 stops while it is open. Up and down move, Left and Right change something, Return does it, and Ctrl-F11 or Escape closes it.

| | |
| --- | --- |
| Reset | As turning it off and on |
| Reset button, NMI button | The X16's own |
| Load a program | Choose a `.prg` |
| Cartridge | A `.crt`, or none |
| Device 8 | The files, or the SD card image |
| Files' directory, SD card | Which |
| Make a new card | An empty image. Left and Right choose the size |
| Processor | 65C02, or 65C816. **It changes at the next reset.** Use the 65C02 unless a program needs the other : it is much quicker on the board |
| Memory | 512K or 2MB, from the next reset |
| Speed | Real, or as fast as it can go |
| Picture | As large as it can be, or 640 x 480 in the middle |
| Player 1 | Which pad is the first. Some games (Chase Vault) ignore the keyboard if there is a pad in port 1 : unplug it, or choose Pad 2 here |
| Volume, Network, Time zone | |

What is chosen is kept in `x16.cfg`, with the files.

## The debugger

| | |
| --- | --- |
| F7, F8 | Step, and step over a call |
| F5 or Escape | Run |
| F9 | A breakpoint at the top line. Again : none |
| 0-9, A-F | The address of the top line. With Shift or Ctrl, the memory's |
| Up, Down | The memory, a screenful back or on |
| F2 | Back to where the CPU is |
| F3, then F4 and F6 | The memory is a page of video RAM or a bank, and the one before or after |
| F1 | Reset |
| Tab, held | The X16's picture |

## Controlling it from the PC

`source/scripts/control.py` controls the emulator from a PC while it runs : the board, over its USB-C cable, or with `-r` the PC version, if that was started with `-control`. In the Windows and Linux downloads it is beside the emulator, as `control.py`, and needs Python 3. It copies files, starts programs, presses keys, takes pictures, reads and changes memory, and measures the speed. [control.md](control.md) has all its commands, as `-h` does.

```
control.py shot   save the display, as shot.png
```

## The launcher

On a board with the launcher, which keeps several systems in its flash, **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift. The machine is stopped at once, as when the board is reset. Without the launcher it does nothing.
