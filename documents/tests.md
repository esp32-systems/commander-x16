# Programs that were run successfully

Every program run on the emulator that worked, with how that was judged. Dates are 24th December 2026 unless it says so. "Same" is a comparison of pictures with the official emulator (R49) by `x16demos.py` : the most pixels in a hundred that differ, at the moments compared.

## Other people's programs

From `X16Community/x16-demo`, on the PC :

| Program | What it is | Result |
| --- | --- | --- |
| `basic/affine.bas` | A textured triangle, by software | Same : 0.01% |
| `basic/raytracer.bas` | A ray tracer (its first lines) | Same : 0.01% |
| `basic/swimmer.bas` | A game | Same : 0.00%. Its first picture : it wasn't played |
| `basic/maze.bas` | A maze | Same : 0.00% |
| `basic/chartable.bas` | The character set | Same : 0.00% |
| `basic/balls.bas` | Bouncing balls | Same : 0.00%, as far as its question (how many) |
| `basic/fractalland.bas` | A fractal landscape | Same : 0.00%, as far as its question (where) |
| `basic-sprite/smiley.bas` | A sprite | Same : 0.00% |
| `cc65-sprite/demo.prg` | 16 balloons, sprites of 64 x 64 | Works. We show 8 on a line, which is all VERA has time for, and the official one 16 (`limits.md`) |

The same as the official emulator, but this proves little, as nothing had been drawn yet or it stopped :

- `charfractal.bas`, `fastfract256.bas` : an empty screen in both, when compared.
- `tile4bpp.bas`, `blinken.bas`, `layer-demo.bas` : only `RUN` showing in both, up to frame 3000.
- `cx16logo.bas` : `?ILLEGAL QUANTITY ERROR IN 600` in both.

From `visual-trials/X16-Hardware-Tests` (MIT), the programs FX's author tested it with, on the PC. Their "elapsed time" is the same too, so the CPU and the sound buffer they time with are right :

| Program | What it is | Result |
| --- | --- | --- |
| `MARIO-KART` | The track, in perspective, by the affine helper | Same : 0.00% |
| `BUTTERFLY`, `BUTTERFLY-NO-TEXT` | A 3D butterfly | Same : 0.05%, which is VERA's version number, and 0.02% |
| `AFF_ROTATION`, `AFF_SHEAR`, with and without the cache, `AFF_FLAT_4BPP` | Turned, slanted and tiled pictures | Same : 0.02% (5) |
| `LINE_8BPP-FX`, `LINE_4BPP-FX`, `LINE_8BPP-NOFX` | 32 lines | Same : 0.02% (3) |
| `POLYFILL-*` | A rectangle of 72 triangles, 8 ways, at 2, 4 and 8 bits | Same : 0.02% (8) |
| `TWOBIT-WRD` | A 3D ship at 2 bits | Works. The official one shows an empty screen, so it isn't compared |
| `MULTACC` | The multiplier and accumulator | Same : 0.02% |
| `SINGLE-WRITE`, `MULTI-WRITE`, `SINGLE-READWRITE`, `MULTI-READWRITE` | Clearing and copying, with and without the cache | Same : 0.02% (4) |
| `TWOBIT-SLW` | A 3D ship at 2 bits | Same : 0.02% |
| `TWOBIT`, `FOURBIT`, `POLY3D-*` (5) | A 3D ship | Works. The shapes are the same, but some colours are lost, as on a real X16 (`limits.md`). `POLY3D-FXPOLY` and `POLY3D-FXPOLY-SLP` lose them all, so show nothing |

## Games, and other people's demos

Speeds are the board's, at 8MHz, with the share of core 0 that is used. "Same" is against the official emulator, on the PC.

| Program | What it is | PC | Board |
| --- | --- | --- | --- |
| Chase Vault 1.0 (Matt Heffernan) | A maze game | Same : 0.00% at its title. Played | 8MHz, 7% at its title, every frame drawn. The owner plays it with a gamepad. With one in port 1 it ignores the keyboard : that is the game's doing |
| Gyre & Gimble (Matt Heffernan) | A puzzle of turning rings | Same but for its animals, which wander at random : 0.73% | 8MHz, 54%, every frame drawn. Rings turned |
| Super Mario Kart demo (`SuperMarioKart-X16-Demo`) | The track in perspective, by VERA FX | Same : 0.05%, which is VERA's version number | 8MHz, 95%, every frame drawn. Driven |
| Dark Delve 1.1 (`VMaxx/DDX16`) | A first person dungeon game | Same : 0.00% at its title | 8MHz, 57%, every frame drawn. As far as its instructions |
| Maelstrom 1.0 (`ahenry3068/Maelstrom-X16`) | Asteroids, at 640x480, in Prog8 | Same : 0.00% at its title | 8MHz, 15%, every frame drawn. As far as its first keys |
| Moria8 2.1.0 (`dcgibbons/moria8`) | Moria, in text | Same : 0.00% at its title | 8MHz, 42%, every frame drawn, at its title |
| XDOD 1.0 (`voidstar78/XDOD`) | Dungeons of Daggorath | Same : 0.00% at "PREPARE!" | 8MHz, 46%, every frame drawn. Started |
| Alter Ego 0.0.2 (`anomixer/alter-ego`) | A puzzle platform game | Same : 0.00% at its title | 8MHz, 53%, every frame drawn. Its first level started |
| BlastGrid 1.0 (`sandlbn/BlastGrid`) | Like Bomberman | Same : 0.00%. In its demo game the players are at another moment : 2.97% | 8MHz, 47%. Every frame drawn at its title, 20 of 60 in its story's scene. Being looked into |
| Battle Blocks, Quetz, Vault of the Vindicator 1.0, Xcadia 1.1.1, X-Train, Rail Gunner (`RAILGUN`) | Games | Same : 0.00% (6), at their titles | Not run |
| Santa's Stackers (`stackers`) | A game | Same : 0.00%, while it loads | Not run |
| Petscii Robots (2024) | A game | Same : 0.36%, then 0.00% | Not run |
| Lunar Rover 2 | A game | 0.29% | Not run |
| `MEGASCROLL`, `mandelbrot-gfx-zoom`, `HAPPYPRIDE`, `TILEDEMO`, `BOING` | Demos | Same, but for what moves being at another moment (the ball, the scroll) | Not run |
| Soul Crystal, `mandelbr8` | A game, and the Mandelbrot set | Same : 0.00%, 0.01% | Not run |
| Wolfenstein 3D (shareware, `wolf-shareware-x16`) | The game | Same : 0.02% at its menu | Not run |
| `NOTDRINKING`, `video`, `RHINE`, `THE-SAGA-LO` | Films, with sound | Play the same, a frame or so apart | Not run |
| Second Reality (2RX16) | The demo | Runs to the city at 32000 frames. The same as the official one for its first 3000, but for VERA's version number | Runs through. 8MHz but for two scenes, at 7.6 and 6.6MHz, where core 0 is full |
| Petaxian 0.5.1 | Like Galaxian, in PETSCII | Same : 0.00%, at "press start" | Not run |
| The new year script demo (`RUNSCRIPT`), `ALBUQUERQUE` | Moving text, and a film | Same : 0.00%, and a frame or so apart | Not run |
| Grid Guard 0.0.6, TransportX16 1.0.0 (demo), Tenebra | Games | Same : 0.00% (3), at their titles | Not run |
| Laserforce 1.0.0 (demo), Metal Gear 1.0.0 | Games | Same : 0.05%, 0.02%. Their own demo games are at another moment | Not run |
| Tomb of Anneis (demo) | A game | Same : 0.00% at its title | Not run |
| Word Slide (`WSX16`) | A word game | Same : 0.00% at its first screen. Not played | Not run |
| Wolfenstein 3D demo | A ROM. Needs 2MB | The same to look at, at 200, 600 and 1500 frames | Not run |

## With a 65C816

| Program | What it is | Result |
| --- | --- | --- |
| `tests/c816` | 16 bit sums, banks, moves, the stack, decimal, VERA, COP, the direct page, jumps, timing | 12 of 12, on the PC and the board. The timing differs from the official emulator's, and is the data sheet's |
| `tests/machine`, `tests/fx`, `tests/sound` | As above | 11 of 11, 8 of 8, 5 of 5, on the PC |
| BASIC, and the shared directory | Saving, loading, running and listing | Right, on the PC |

## The ROM's own tests

| Program | What it is | Result |
| --- | --- | --- |
| `dos.bas`, `dos_lfn.bas` | The ROM's tests of files | Pass, PC and board, with the shared directory and with an SD card image |
| Loading into video RAM (`x16dos.py`) | `VLOAD` of 3000 bytes. Ours, not the ROM's | Pass, PC, both ways |

## Ours

| Program | What it is | PC | Board |
| --- | --- | --- | --- |
| Dormann's 6502 and 65C02 tests | Every instruction | Pass | Pass (in phase 1's program) |
| `tests/sanity/loops.asm` | Seven loops, for speed | | All hold 8MHz (`limits.md`) |
| `tests/machine/machine.asm` | Memory, VIAs, clock, interrupts | 11 of 11 | 10 of 10, before the last was added |
| `tests/fx/fx.asm` | VERA FX | 8 of 8 | 8 of 8 |
| `tests/sound/sound.asm` | The FIFO and YM2151, as the CPU sees them | 5 of 5 | Not run |
| `x16sound.py` | 36 recordings, against the official emulator's | 36 of 36 | Not run |
| `x16modes.py` | 13 screen modes, against the official emulator's | Identical | Not run |
| `x16input.py` | Pads, the mouse, and a small game in BASIC | 21 of 21 | 21 of 21 |
| `tests/stress/stress.asm` | Layers, sprites, FX and sound together | Works, none skipped | Works at 8MHz, with 66% of frames skipped when all is on |
| The manual's FX multiplication (69 x 420) | | 28980, which is right | Not run |
| A `.crt` cartridge with NVRAM | Counts its runs | Pass, 3 runs | Not run |
| A one bank ROM cartridge, by the menu | | Pass | Not run |

## Not successful

- `mode4-demo`, `mode7-demo`, `sprite-demo` (from `x16-demo/assembly`) and `petdrawx16` : nothing after `RUN`, in the official emulator either. They look to be for early machines.
- `WIREFRAM` (Matt Heffernan) and Where's Bernie (`xci-wheresbernie`) : end in the monitor, in the official emulator too.
- `XMAS2020`, `MAKEWAVE`, `ZOOMTEXT` (Matt Heffernan) : end in the monitor in ours, and the official emulator stops, saying the CPU reached $FFFF. They are from 2020, for older machines (`XMAS2020` sets the ROM bank at $9F60, where it was then).
- `STNICCC` (`stniccc_x16.zip`) : stops at an empty screen, in the official emulator too.
