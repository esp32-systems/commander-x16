# The scripts

Python 3 programs, in `source/scripts`, run on the PC. The start of each says how it is used.

| Script | Does |
| --- | --- |
| `control.py` | Controls the emulator, on the board, or the PC with `-r` |
| `getroms.py [directory]` | Gets the ROM from its own project, and checks it : [roms.md](../roms.md) |
| `boardlog.py` | Shows the board's log for a time, resetting it first |
| `bin2c.py` | Makes a C file of a binary one. The build uses it for the ROM |
| `sdimage.py` | Makes SD card images, looks in them, and puts files in them |

`control.py` and `boardlog.py` need pyserial (`pip install pyserial`) for the board.

## The tests

Those that compare need the official emulator, R49, in `build/x16emu-r49`.

| Test | Of |
| --- | --- |
| `x16compare.py source/tests/machine/machine.asm` | Memory, VIAs, the clock and interrupts, here and in the official emulator. `fx/fx.asm` and `sound/sound.asm` are the same for VERA FX and the sound |
| `x16compare.py -c816 source/tests/c816/c816.asm` | The 65C816 |
| `x16modes.py` | 13 screen modes, against the official emulator |
| `x16dos.py` | The ROM's own tests of files, in the shared directory and an SD card image |
| `x16sound.py` | Recordings, against the official emulator's |
| `x16input.py -r` | Pads and the mouse (it pretends they are there). The PC's emulator has to be running, with `-control` |
| `x16demos.py` | Other people's programs, here and in the official emulator |
| `x16stress.py` | Everything at once, with the figures |
| `tests/video` | The drawing, against a model |
| `tests/sanity`, `tests/sanity816` | The first speed tests, on the board, for each CPU |
| `tests/testdisplay` | The board's display |
| `components/cpu65c02/test` | Dormann's tests of the 65C02 |
