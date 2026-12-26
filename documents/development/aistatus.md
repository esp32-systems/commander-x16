# Status, for an AI picking this up

**Version 1.1 is released**, and its own files were tried on Linux, Windows (Wine) and the board, where it keeps to full speed (26th December 2026).

Started 24th December 2026, so that another model (or person) can carry on. It stands alone : read this first, then `plans.md`, then the document for the part you are working on.

**TICK EACH BOX IN `plans.md` THE MOMENT THAT PART IS DONE, BEFORE STARTING THE NEXT.** Not at the end of a phase, not several together, and without being asked. The owner has had to say this too many times.

Keep this file up to date : at the end of each phase, and when you finish a piece of work, change "Where it is now" and "What is left". What has changed goes in `changes.md`.

**The Commodore 128 (`/aux/systems/commodore-128`) is the reference design** for all of these emulators. `/aux/systems/common/reference.md` says what that is : layout, build, modules, comments, documents, and how the work is done. Follow it. What is outstanding is in `../todo.md`.

## What it is

An emulator of the Commander X16 (https://www.commanderx16.com/) : a 65C02 at 8MHz, up to 2MB of banked RAM, the VERA video chip (640 x 480, two layers, 128 sprites), a YM2151, VERA's own sound, and an SD card with CMDR-DOS. It is to run on the Olimex ESP32-P4-PC (HDMI, USB keyboard, SD card) and, from the same code, on a PC with SDL3. Only the hardware layer differs : that is what "twin", or "dual system", means here. It is C, with Python scripts.

It is modelled on `/aux/systems/spectrum-next`, by the same owner, Paul Robson. Read that project's `aistatus.md` and `plans.md` too : its framework, build system, menu and `control.py` are the base for this one.

## Where it is now

**It works**, on the PC and the board, at 8MHz with 59.5 frames a second : BASIC, CMDR-DOS, both layers, sprites, FX, the PSG, PCM, YM2151, pads, mouse, cartridges, card images, the shared directory, and the menu (Print Screen). 24th December 2026. It is a local git repository, since 25th December 2026.

- Phases 1 to 11 are done. The owner has listened to the sound on the board. Phase 12 (speed) is under way. 13 (65C816) works. 14 (real programs) is under way : about 45 of the owner's and others' games and demos start and look right on the PC, and the first ten or so on the board. 15 (documents) is part done.
- `limits.md` has the speeds, and where it differs from the official emulator on purpose. `validation.md` lists every program that was run successfully : add to it.
- **VERA and the file system are functional, not cycle exact**, and can assume the common settings of the control registers. The owner said so. **VERA's fundamentals can be assumed not to change during a frame.**
- **Sprite collisions are not emulated, at all**, as the owner asked. Don't work them out, or test them.
- `MARIO-KART` (FX's author's) runs at 98%. The owner said to leave it to the end.

`plans.md` has a tickbox for each part. It is the exact state.

## What to do next

`../todo.md`, then optimisation.

## What is already known

| | |
| --- | --- |
| 65C02 in the X16's memory map, on the board | 20.7MHz flat out, so 39% of a core at 8MHz. From Dormann's tests, with no display, I/O or drawing |
| 65C816 on the board, from PSRAM | 13.2MHz flat out, so 61% of a core at 8MHz |
| CPU cycles in a line, and a frame | 256, and 134,400 |
| Frames a second | 59.52 (25MHz / 800 / 525) |
| Core 1's time for a line | About 12,600 cycles, or 19 a pixel, for all it does |
| YM2151, PSG samples a second | 55,930, and 48,828 |

## Checked, and not checked

Read in the source on 24th December 2026 :

- VERA's line and frame, when its interrupts happen, the sprites' time limit (798 clocks), collisions being reported at vertical blank, and the order of the layers : from `vera-module` at `6e8bea6` (v48.0.1).
- The memory map, I2C devices, the YM2151's busy time : from `x16-docs` at `a6efd02`.
- The newest official emulator release is R49, of 19th November 2025, and its README says each release includes a matching `rom.bin`. Both are in `build/x16emu-r49`.

## Traps

- **The board's SD card has the owner's files from other projects.** The X16's directory there is `/x16`. Tests use only their own (`/x16-dostest`), and remove it. Never wipe anything else.
- Drawing is on core 1, behind the CPU, and reads video RAM as it is by then. `VERAVideoMoving()` has it catch up when a program swaps screens.
- The official emulator with `-sound none` stops programs that time themselves by the PCM buffer.
- The board ends the control link after 10 seconds with no command, and turns its log back on. `control.py` says hello again by itself, but another program using the port must too.
- The official emulator minds the case of names on Linux, and ours doesn't. It also won't follow links out of its directory. If only it can't find a file, look there first.
- Games' files go in `build/games` (not in the project), and on the board in `/x16/<name>`. `x16demos.py` compares one with the official emulator : a match with a black picture proves nothing, so look at it.
- Don't build other people's programs : use ready built ones.
- The X16's editor takes one row : a line typed at BASIC must be 80 characters or less.
- **Use release R49 of the ROM and the official emulator, together.** Their `master` branches are newer (February and November 2026), and the ROM's README warns that versions must match.
- The guide's memory map says `$9FB0`-`$9FBF` are the official emulator's own registers. A real X16 has nothing there.
- Sprite and palette memory, and the PSG's (`$1F9C0`-`$1FFFF`), can only be written. Reading gives what was last written to video RAM there.
- The 65C816 hasn't got the 65C02's `BBR`, `BBS`, `RMB` and `SMB`. The 65C02 here has.
- `c65-emulator`'s build directory has xemu's code in it, with a 65C22. It was only downloaded for a test. Use `eloise`'s.
- On the board, large arrays go on the heap, not in static memory, or it fails while starting (`/aux/claude/c65-emulator/documents/development/hardware.md`).
- The board is `/dev/ttyACM0`, and is shared with the other projects : it has whichever was uploaded last.

## Working rules

The same as `spectrum-next`'s, but for the first :

- Commit at the end of each stage, and push it : that is routine (the owner, 25th December 2026). It is https://github.com/esp32-systems/commander-x16, which is public. GitHub builds each push, and makes the releases : `github.md`, which says what to check first.
- **Code is copied only from `/aux/claude` and `/aux/systems`.** Keep its notices, and list it in `sources.md`. **Never copy code from outside**, such as the official emulator, `ymfm` or VERA's Verilog. They can be read for facts, also listed there, and run for validation.
- **Go from one phase to the next without stopping, and without asking** (the owner, again, 24th December 2026). At the end, work on optimisation.
- **Where sources disagree, the order in `plans.md` decides.** VERA's source is first. The official emulator is a comparison.
- **Tick each part of `plans.md` the moment it is written**, before starting the next, never several at the end : the owner watches it to see what is going on. Only the "Done when" lines wait for the tests.
- **On the board the CPU has core 0**, with only what must be there. Drawing, USB and any new task go on core 1.
- **Use the C128's layout and commenting standard.** Source files start with the boxed header (Name, Purpose, Date, Author), functions have `/** @brief */`, and comments after code start in column 85.
- Documents are in short plain sentences, with " : " before an explanation. If something the user can see changes, change its document.
- A new part has to be added in two places : `source/components/CMakeLists.txt` (board) and `source/runtime/CMakeLists.txt` (PC).
- Don't change anything in the other projects. Copy from a commit.
- Test what a change affects, not everything every time.

## What is left

`../todo.md`, and the boxes in `plans.md` that aren't ticked.
