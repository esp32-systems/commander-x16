# Changes

What has changed, newest first. What was done before this was started is in `plans.md`.

## 25th December 2026

### ROMs are files on the SD card

- They aren't built in. Each is a file in `/roms/x16/`, read when it starts (`components/roms`). It lists any that are missing, and waits. `../roms.md`.
- `getroms.py` fetches them, and `control.py roms` sends them to the board.

### The C128 is the reference design

- It is a local git repository. The ROM isn't in it.
- The shared parts (`display`, `storage`, and the PC's `runtime`) are the C128's newer ones.
- The documents are arranged as the C128's are, with `todo.md`, `enhancements.md`, `changes.md`, `tests.md` and `components` added.
