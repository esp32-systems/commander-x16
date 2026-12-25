# Limits, and what was measured

## What isn't emulated

- **Sprite collisions, and their interrupt.** None are ever reported.

## Where it differs from the official emulator, on purpose

- **Sprites on a line.** VERA has 798 clocks for them, and each takes 3, 1 a pixel, and 2 for each word of video RAM. So 8 of 64 x 64 at 8 bits, and the rest of the line's aren't drawn. The official emulator (R49) allows more. Ours is from VERA's source.
- **FX cache writes over the colours.** In VERA's source a write to `$1FA00-$1FBFF` changes a colour, whether or not it is a cache write : that one byte is what the CPU wrote. The official emulator leaves the colours alone. Programs with a second screen at `$10000` that clear too much of it lose some colours, on ours and on the real thing (its author's source has a note that this happens "only on real HW").
- **Stepping back past address 0.** The address has 17 bits, so it goes to the top of video RAM, and a write there can change colours. The official emulator's goes negative (`$9F22` reads `$FF`), and the colours aren't changed.

## Swapping screens on the board

The drawing is on the other core, a little behind the CPU, and reads video RAM as it is by then. A program with two screens that swaps them, then clears the old one at once, could have its lines cleared before they were drawn. So a change of a layer's map or tiles waits for the drawing, but only while the machine is ahead of real time. If it isn't (a program that needs all of core 0, or running flat out), it can still flicker. A program that swaps in the middle of a frame has a tear there on a real X16 too.

## Phase 1 : is it fast enough? (24th December 2026)

Measured on the Olimex ESP32-P4-PC by `source/tests/sanity`, with the display on. **The CPU is green.** The drawing was amber, until the tiles and sprites were done 16 pixels at a time.

### The CPU, on core 0

| 65C02 program | Flat out | Stopped at each line, with interrupts | Of core 0 at 8MHz |
| --- | --- | --- | --- |
| Dormann's 6502 and 65C02 tests (both pass) | 20.8, 21.0MHz | | |
| Ordinary code in fixed RAM | 23.3MHz | 22.6MHz | 35% |
| Calls to ROM and RAM banks, a change every 80 cycles or so | 13.3MHz | 13.1MHz | 61% |
| Banked RAM to VERA's port | 18.5MHz | 18.2MHz | 44% |
| Filling video RAM | 13.4MHz | 13.2MHz | 60% |
| Copying video RAM, port to port | 14.1MHz | 13.9MHz | 57% |
| 16K of ROM code with no loops | 20.3MHz | 19.9MHz | 40% |
| 256K of ROM code with no loops | 17.3MHz | 17.0MHz | 47% |

The same programs in the finished machine (24th December 2026), flat out, with the display and sound going. **All hold 8MHz** :

| 65C02 program | Flat out | Of core 0 at 8MHz |
| --- | --- | --- |
| Ordinary code in fixed RAM | 20.9MHz | 38% |
| Calls to ROM and RAM banks | 13.0MHz | 61% |
| Banked RAM to VERA's port | 14.9MHz | 54% |
| Filling video RAM | 11.3MHz | 71% |
| Copying video RAM, port to port | 11.6MHz | 69% |
| 16K of ROM code with no loops | 17.4MHz | 46% |
| 256K of ROM code with no loops | 14.9MHz | 54% |

- The ordinary code was first measured at 15.5MHz in the finished machine. An interrupt was waiting, but masked, and the CPU looked at it before every instruction. It is now put aside until something may unmask it (`c02.held`), and costs nothing. The two for ROM code, and the one for banks, haven't been measured again since.
- The memory map is a table of eight 8K regions (`map_region.c`). With 256 byte pages, as `cpu65c02`'s own test has, changing banks took 73% of the core.
- The 65C816 runs from flash, as it is too big for internal RAM beside the rest. In the finished machine, flat out : ordinary code 11.1MHz, banked RAM to VERA 9.0MHz, filling video RAM 8.6MHz, port to port 8.3MHz. That is **only just enough** : a program that uses VERA all the time, or FX, may run slowly with it. The 65C02 is much quicker, so use that unless a program needs the 65C816.
- The 65C816's cycles are the data sheet's. The official emulator's aren't, for 16 bit accesses, or a direct page that isn't at a multiple of 256.

### Drawing, on core 1

There are 16.8ms for a frame. All of these redraw everything.

| | By software, copied | By software, mixed | By the P4's scaler, mixed |
| --- | --- | --- | --- |
| 80 x 60 text | 16.7ms | 22.7ms | 13.0ms |
| The worst 640 x 480, a word at a time | 26.0ms | 32.1ms | 20.1ms |
| The worst 640 x 480, 16 pixels at a time | | | 13.5ms |
| The worst 320 x 240 (3 x 3, not mixed) | 13.2ms, then 12.8ms | | |

- "The worst" is two 8 bit tile layers, a quarter of each see through, and ten 64 wide sprites on every line.
- Copying to the frame buffer takes about 12ms whatever is drawn. So the scaler (the PPA) is used for 640 x 480 : it scales, mixes and copies while core 1 draws.
- The P4's 128 bit registers do the tiles and sprites. Making the worst frame's lines went from 12.5ms to 4.9ms. The lines are checked against the plain code. **Video RAM has to start at a multiple of 16**, as those loads ignore the bottom 4 bits of an address.
- The dummy YM2151 is 17.6% of a core, and the PSG 5.6%.

### Everything at once

630 frames of each picture, with the seven programs in turn :

| Sound on | Picture | CPU late | Drawn | Worst program, of core 0 |
| --- | --- | --- | --- | --- |
| Core 1 | Text | 0 | 95% | 70% |
| Core 1 | Worst 640 x 480 | 0 | 57%, then 91% | 69% |
| Core 1 | Worst 320 x 240 | 0 | 97%, then 99% | 70% |
| Core 0 | Text | 0 to 3 | 99% | 98% |
| Core 0 | Worst 640 x 480 | 0 | 78% | 92% |
| Core 0 | Worst 320 x 240 | 0 | 100% | 95% |

- **The sound goes on core 1.** On core 0 there is nothing left for the rest of the machine.
- 58K of internal RAM was left, with two copies of video RAM.

### What this didn't test

- VERA's writes weren't queued : they go straight to video RAM, as the plan is to share one copy. The drawing had a copy of its own, so its picture didn't change under it.
- There was no VIA, SMC, SD card, USB or real sound output, and the YM2151 is only a guess at the cost.
- Lines that haven't changed weren't left out, which will help most real pictures.
