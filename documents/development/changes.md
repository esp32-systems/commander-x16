# Changes

What has changed, newest first. What was done before this was started is in `plans.md`.

## 26th December 2026 : since version 1.0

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
