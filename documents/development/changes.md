# Changes

What has changed, newest first. What was done before this was started is in `plans.md`.

## 1st January 2027 : version 1.5

- **Ctrl-F11 opens the menu**, and closes it. It was Print Screen, which Windows and Linux use for a picture of the screen. Print Screen is now an ordinary key.
- **The Windows and Linux downloads have `control.py`**, which works the emulator from a script or the command line. It needs Python 3. `control.md` has its commands.
- `install.md` explains the launcher, which keeps several emulators on the board.

## 1st January 2027 : version 1.4

- **On the SD card, everything but the ROMs is in `/software/commander-x16`**, which was `/commander-x16`. Move yours, or it won't find them. That is the games, the disks, and the settings. The ROMs stay in `/systems/roms/commander-x16`.
- **The 65C02's decimal `SBC` is right for bytes that aren't decimal** (with a digit from A to F) as well : `$00 - $0F` is `$8B`, not `$9B`. No program is known to need it. Found by the published tests of each opcode, in the Foenix F256's emulator.
- **On the PC, a file is started by its name by itself**, as the last thing on the line. `-start` is for one on the storage. `usage.md` has them.
- The parts that the emulators have in common are in one place, https://github.com/esp32-systems/components, as `source/shared`. Nothing is different to use. A `git clone` needs `--recurse-submodules`, or the first `make` fetches it.

## 29th December 2026 : version 1.3

- **On the SD card, the ROMs go in `/systems/roms/commander-x16`**, which were in `/roms`. **Everything else is in `/commander-x16`**, which was `/x16`. Move yours, or it won't find them.
- **A quick tap of Scroll Lock always stops it for the debugger**, and quick taps of the debugger's own keys work too. One that was let go before the debugger looked was missed.
- **The menu's lists start in `/commander-x16`**, if it is there and nothing has been chosen yet, and not at the top of the card. The clock chip's memory is kept there too.
- **VERA FX writes its whole cache in fewer instructions**, which is what clearing, copying and turned pictures use. `MARIO-KART` has little to spare on the board. How much this gives there isn't measured yet.
- **The lists of files show everything.** What can't be used here is grey, after the rest.

## 28th December 2026 : version 1.2

- **Shift-Pause goes to the launcher's menu**, and so does Ctrl-Alt-AltGr with Shift, on a board that has the launcher.
- The mouse's right button is the right one. It was the middle one.
- **`control.py` is the same in every one of these emulators.** What is only for this one is in `machine.py`, beside it. All the commands are in `documents/control.md`. Some have changed : `run` takes its frames in decimal. It can `try` a file from the PC, and `shot` takes PNG or PPM.
- **The debugger's keys are the same in every one of these emulators.** Up and Down move its memory, and Escape runs it. They are all in `documents/usage.md`.
- **The debugger's cycles are those since the frame began**, in decimal.
- **The debugger's names are green and its values cyan**, in columns.

## 26th December 2026 : version 1.1

- **Making it quicker was tried again, and nothing was kept.** Running the program from PSRAM (`CONFIG_SPIRAM_XIP_FROM_PSRAM`) gives the same speeds : the 65C02 18.55MHz in a loop of sines both ways, and the 65C816 9.90 and 9.95. `MARIO-KART` is at full speed, 59.5 frames a second and 8.00MHz, with 95% of core 0. 26% of that is the 65C02, 18% VERA's affine helper, and the rest is spread thinly.
- **The board's green LED flashes while something loads.**
- **The VIA's timer 1 doesn't go off again after a one shot** if free running is turned on later, until the timer is written. The Oric's ROM showed it.
- **In a list of files, a letter goes to the first name that starts with it**, and again to the next.

## 25th December 2026

### GitHub builds it, and it is as the reference says

- A Linux version, a Windows one, and a file for the board, on each push, and a release for each tag. `github.md`.
- It is under the MIT licence, with the parts by others in `NOTICE`. `install.md` says how to put it on the board or run it on Windows.
- ROMs are loaded into PSRAM, so the internal memory is left for the machine.
- The menu's keys follow the reference : Ctrl-F12 is turbo. `-load` runs a program, as on the others.

### ROMs are files on the SD card

- They aren't built in. Each is a file in `/roms/x16/`, read when it starts (`components/roms`). It lists any that are missing, and waits. `../roms.md`.
- `getroms.py` fetches them, and `control.py roms` sends them to the board.

### The C128 is the reference design

- It is a local git repository. The ROM isn't in it.
- The shared parts (`display`, `storage`, and the PC's `runtime`) are the C128's newer ones.
- The documents are arranged as the C128's are, with `todo.md`, `enhancements.md`, `changes.md`, `tests.md` and `components` added.
