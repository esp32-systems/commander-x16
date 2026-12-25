# Plan : Commander X16 emulator, SDL3 and ESP32-P4-PC

**Status : written 24th December 2026. The owner said to continue the same day, and phase 1 is started.** What was decided, and what is still to be answered, is in "Decisions", at the end.

An emulator of the Commander X16 (https://www.commanderx16.com/). It is a twin design, modelled on `spec-next` : one set of library code, which runs in two places.

- **On the board** : the Olimex ESP32-P4-PC, with HDMI, a USB keyboard, mouse and gamepads, and the SD card.
- **On the PC** : the same code in an SDL3 window, the SD card being a directory. Only the hardware layer differs.

Both have the menu, the debugger and `control.py`.

**The CPU has to run at its full 8MHz on the board.** That is a requirement, so phase 1 measures it before anything else is built, and the rest waits for the answer.

## Ground rules

- **Code is only copied from `/aux/claude`.** What wasn't written by the owner keeps its notices, and is listed in `documents/sources.md` with its licence. Things that a build downloaded there (xemu's `via65c22.c`, for one, is in `c65-emulator`'s build directory) are not part of it.
- **No code from outside is copied** : not the official emulator, its `ymfm` sound library, Box16, or VERA's Verilog. They are read for facts, and run for validation. Each fact used is listed in `sources.md`.
- **The ROM is data.** See "The ROM".
- **Where the sources disagree, the first in the list below wins.**
- **Accuracy** : VERA and the file system are **functional, not cycle exact** (the owner, 24th December 2026). The picture is drawn a line at a time, with the registers as they are at that line. The common settings of the control registers are what is made to work, and made quick. Unusual ones can be approximate, or left out, and are then listed in `limits.md`. The aim is that BASIC, CMDR-DOS, and X16 games and demos run properly at the right speed.
- **Style** : the layout and commenting standard of `spec-next` and `aquarius-plus`. The boxed file header, `/** @brief */` comments, one component per chip, documents in short plain sentences. C, with Python scripts.

## The sources, in order

| | Source | Used for |
| --- | --- | --- |
| 1 | VERA's FPGA source, https://github.com/X16Community/vera-module, v48.0.1, commit `6e8bea6` | Video, PSG, PCM, SPI, FX |
| 2 | The ROM's source, https://github.com/X16Community/x16-rom, release R49 | How the KERNAL uses the hardware |
| 3 | The reference guide, https://github.com/X16Community/x16-docs, commit `a6efd02` | Memory map, SMC, clock, everything else |
| 4 | Data sheets : W65C02S, W65C816S, W65C22, YM2151, MCP7940N | The chips |
| 5 | The official emulator, https://github.com/X16Community/x16-emulator, release R49 | Comparison : see "Validation" |

## What is being emulated

| Part | What it is |
| --- | --- |
| CPU | 65C02 at 8MHz. A 65C816 instead, chosen in the menu (phase 13) |
| Memory | 40K fixed RAM, 512K or 2MB banked RAM (8K at `$A000`), 512K ROM (16K at `$C000`), cartridges in banks 32-255 |
| Video | VERA : 640 x 480, two layers (tiles or bitmap, 1 to 8 bits a pixel), 128 sprites up to 64 x 64, 256 colours from 4096, scaling, 128K of its own RAM, and the FX helpers |
| Sound | YM2151 (8 channels of 4 operator FM), VERA's PSG (16 voices), VERA's PCM (a 4K FIFO, up to 48kHz stereo) |
| Storage | The SD card, by VERA's SPI. CMDR-DOS, in the ROM, does the FAT32 |
| Input | Keyboard and mouse through the SMC (I2C), four SNES pads (VIA 1) |
| Other | Two 65C22s, a real time clock with 64 bytes of memory (I2C) |

**Not included** : the serial (IEC) bus, so no 1541s ; VERA's composite and RGB outputs, and interlace (a program that asks for them gets the VGA picture) ; expansion cards ; the X16 GS ; updating the SMC's, VERA's or ROM's firmware.

## What is reused

`spec-next` is the base. Copy from a commit (`32ff9ed`), and don't change anything there.

| Part | From | Changes |
| --- | --- | --- |
| Build system, SDL3 runtime, layout, `common`, `display`, `usb`, `hid`, `keyboard`, `sound`, `storage`, `control` | `spec-next` | Names, and the machine's commands in `control`. `display` needs 480 lines (below) |
| SD card by SPI, from an image file | `spec-next` : `next_sdcard.c` | VERA's registers in front of it |
| Queueing the picture for core 1 | `spec-next` : `next_video.c`, and `aquarius-plus` : `aqvideo` | The method, not the code |
| Menu, settings | `spec-next` | New contents |
| 65C02, its tests and its X16 memory map | `c65-emulator` : `cpu65c02`, `tests/test65c02` | None planned for the core. It passes Dormann's tests |
| 65C02 disassembler | `old/creativision-plus` : `c02_disassemble.c` | |
| Debugger | `spec-next`'s, with the 65C02's registers | VERA and the banks |
| 65C816 | `old/x65` : `cpu65816` | The X16's memory map. It passes 157,011 single step tests |
| 65C22 | `eloise` : `machine/library/via` | None planned |
| FM sound | `old/x65` : `sgu1` | It isn't a YM2151. What it teaches is how to make FM quick on this chip |

New : VERA (video, FX, PSG, PCM), the YM2151, the SMC and clock, and the machine (memory, I/O, frame loop, keys).

## Layout

```
Makefile                      top level : build, clean, emulators
source/x16/                   the application : main.c, help.txt, Makefile, CMakeLists.txt
source/components/
    common display usb hid keyboard sound storage network control      from spec-next
    cpu65c02/ cpu65816/       the CPUs ; and the debugger
    via/                      from eloise
    vera/                     NEW : registers and memory, FX, layers, sprites, PSG, PCM, SPI
    ym2151/                   NEW
    x16/                      NEW : memory, I/O, frame loop, SMC, clock, keys, pads, SD card, menu
source/runtime/               the PC's hardware layer ; runtime/storage is its SD card
source/environment/           the build system, board and PC
source/scripts/               control.py, boardlog.py, sdimage.py, x16compare.py
source/tests/                 test applications ; tests/sanity is phase 1's
run/                          scripts to run the PC version
documents/                    plan, aistatus, changes, limits, gettingstarted, hardware, sources, components/, scripts/, reference/
```

A new component goes in both `source/components/CMakeLists.txt` and `source/runtime/CMakeLists.txt`.

## The hardware, as the design needs it

These go into `documents/hardware.md`, in full, in phase 2.

### Timing

- VERA runs at 25MHz. A line is 800 clocks, and a frame 525 lines, 480 of them shown : 59.52 frames a second.
- At 8MHz that is **exactly 256 CPU cycles a line, and 134,400 a frame.**
- The vertical blank interrupt is at the end of line 479. The line interrupt can be on any line.
- VERA draws a line while the one before it is being shown, so changes are seen a line later.

### Memory

- `$0000` and `$0001` choose the RAM and ROM banks, and read back. `$9F00`-`$9FFF` is I/O.
- The CPU's view is a table of 256 byte pages, as `cpu65c02`'s X16 test already has. Changing a bank changes the table's pointers : 32 for RAM, 64 for ROM. Programs change banks very often, so this is measured in phase 1.

### VERA

- The CPU never sees video RAM. It reads and writes it through two ports (`$9F23`, `$9F24`), whose addresses step by themselves. So every write is a call into VERA, and programs do little else : it is as important to the speed as the CPU.
- FX changes what the ports do : a 32 bit cache written at once, transparent writes, a multiplier, and line, polygon and affine helpers.
- Sprites have a time limit, not a number : 798 clocks a line, shared with fetching from memory. What doesn't fit isn't drawn. Here it needn't be exact : a simple limit is enough, to bound the drawing.
- **Sprite collisions** are worked out by drawing, and reported at vertical blank. **They are not emulated** (the owner, 24th December 2026) : none are ever reported, and their interrupt never happens. The registers are there, and the masks are kept in sprite memory, but do nothing.
- The PSG makes 48,828 samples a second (25MHz / 512).

### The YM2151

- 3.58MHz, and a sample every 64 clocks : 55,930 a second. All 32 operators are worked out for each.
- After a write it is busy for about 150 CPU cycles, and ignores writes. Programs test the busy flag, so it is needed.

### Starting up

The KERNAL needs the VIA, I2C, the SMC, the clock and VERA before it prints anything. With no SD card it still gets to BASIC. So **BASIC's first screen needs text, but no SD card**, which decides the order of the phases.

### The SD card

The X16 reads sectors, by SPI, so the card is **an image file** (`.img`, FAT32) on the board's own card, as `spec-next` does. An image is awkward for one program from the PC, so phase 9 also has a **shared directory** : the KERNAL's file calls are caught, and use a directory of the board's card. The official emulator calls this HostFS.

### The ROM

R49 (November 2025) is the newest release, and comes in the official emulator's download, as `rom.bin`. It goes in `documents/reference/`, and is built in. A `rom.bin` on the storage is used instead, if there is one.

**Its licence matters if this is ever published.** The KERNAL and BASIC are Commodore's and Microsoft's, and the X16 project's licence is for use "in the context of the X16 computer". This project is local, so it doesn't matter yet.

## The board

### The two cores

| Core | |
| --- | --- |
| 0 | The CPU, and what it touches : memory, VIA, VERA's registers and ports, SD card, SMC |
| 1 | **All the drawing**, copying it to the display, USB, playing the sound |
| To be decided by phase 1 | Making the sound. `spec-next` does it on core 0. The YM2151 may be too much for either |

Video on core 1 is the design from the start, not something to fall back on. The CPU never waits for it : if a frame isn't drawn in time, the next one isn't drawn.

### Drawing

- **There are 480 different lines, twice as many as any of the earlier machines.** Core 1 has about 12,600 of its cycles for each line, or 19 a pixel, for everything it does.
- Many games are 320 x 240, by VERA's scaling. Then each line is made once and shown twice, and is half as wide, so it is about a quarter of the work. That case has its own code.
- Lines that haven't changed aren't sent to the display.
- Core 1 must see video RAM as it was when each line was drawn. Either it has its own copy, changed from a queue (128K more internal RAM), or it shares one, and a change can show a little early. As the picture is functional, **sharing one is tried first** : it needs no queue for video RAM, and saves the memory.

### The display

It is always 1280 x 720, so 640 x 480 is shown as 960 x 720, 1.5 times each way. Two lines become three :

- 320 x 240 comes out exactly, each pixel 3 x 3.
- 640 x 480 doesn't. The middle one of each three is a mixture of its neighbours, or a copy of one of them if that is too slow. BASIC starts in 80 x 60 text, so how readable this is matters from the beginning. 640 x 480 unscaled, in the middle of the screen, is in the menu.

The display is 60Hz and the X16 59.52, so about every two seconds a frame is shown twice.

### Memory

About 570K of internal RAM is free. The fixed RAM (40K), video RAM (128K, perhaps twice) and the tables go there. Banked RAM and ROM are in PSRAM, through the cache. The KERNAL's and BASIC's ROM banks (32K) go in internal RAM if it measures faster.

## Will it be fast enough?

What has already been measured on this board, by the earlier projects :

| | Flat out, on one core | So at 8MHz |
| --- | --- | --- |
| 65C02, in the X16's memory map (`c65-emulator`) | 20.7MHz | 39% of core 0 |
| 65C816, from PSRAM (`old/x65`) | 13.2MHz | 61% of core 0 |

So **the 65C02 alone fits, with room to spare.** But that doesn't answer the question :

- Dormann's tests stay in one place, do no I/O, and hardly touch PSRAM. An X16 program writes to VERA constantly, and changes banks.
- The display reads its frame buffer from the same PSRAM all the time, and core 1 writes to it.
- The drawing is twice the lines of `spec-next`, whose worst pictures needed 48ms for a frame. There are 16.8ms here.
- Nobody has made a YM2151 here. The nearest is `old/x65`'s FM chip, which took 30% of a core at its busiest, after a lot of work.

## Validation

The official emulator is a second opinion, not the reference. It is run, never copied. Its Linux download (R49) has the program and the ROM.

- `source/scripts/x16compare.py` runs a program in both, then compares memory, video RAM and the picture. The official one has `-testbench` (load, run, and read memory and registers, with no window), `-dump`, `-gif` and `-wav`.
- It has gaps : raster effects in the middle of a line need `-midline-effects`, and it calls its 65C816 experimental. Where the two differ, VERA's source says which is right.
- The YM2151 is compared with the `-wav` recordings, by spectrum and envelope.
- The ROM's own tests (`x16-rom/test`) are run as programs.
- Tests of ours that check pictures do it against a separate model, as `spec-next`'s do.

## Keys

| Key | |
| --- | --- |
| Print Screen | The menu |
| Scroll Lock | The debugger |
| Ctrl-Escape | Reset |

As in `spec-next`. On a real X16, Ctrl-Alt-Print Screen is the NMI (it goes back to BASIC), so with Ctrl and Alt held it is passed on. The X16's other special keys (Pause for RUN/STOP) are left alone.

## Phases

Each phase ends with it working on the PC **and** built for the board, and from phase 5 on, tried on the board. **Each part's box is ticked in this file the moment that part is written, before the next is started.** Never several at once, and never at the end of a phase : the owner watches this file to see what is going on. Only the "Done when" lines wait for the tests. A part that is only partly working stays unticked, with a note. `aistatus.md` is updated at the end of each phase.

### 1. The sanity check : is it fast enough?

A test program for the board, `source/tests/sanity`. There is no X16 yet : only the CPU, a memory map, enough of VERA to cost the right time, and dummy drawing and sound. All of it is on the real display, as the PSRAM is shared. What works here is kept for the later phases.

**The CPU, on core 0.** Each is flat out, in MHz, and is a loop written with 64tass :

- [x] The framework copied from `spec-next`, enough to start the board and show something. (`testdisplay` builds for both, and runs on the board : 62 or 63 updates a second.)
- [x] Dormann's tests again, to get the 20.7MHz. (20.6 and 20.8, with the display on. Both pass.)
- [x] Ordinary code in fixed RAM : zero page, `(zp),Y`, calls, branches. (23.5MHz.)
- [x] Code running in banked ROM, and in banked RAM, changing bank often. (13.4MHz, changing every 80 cycles. 16K of ROM code with no loops 20.4MHz, 256K of it 17.3MHz.)
- [x] Copying 64K from banked RAM to VERA's port, and filling video RAM. This is the likely worst. (18.9MHz, and 13.4MHz. Port to port 14.1MHz.)
- [x] All of these with interrupts 60 times a second and the CPU stopped at every line (256 cycles), as the real loop will. (The worst 13.2MHz, so 60% of core 0. Core 1 was idle.)
- [x] The same for the 65C816. It is only for information : it doesn't decide anything here. (7.4 to 9.2MHz, from flash.)

**Core 1.** In milliseconds a frame (there are 16.8) :

- [x] 80 x 60 text, all of it changing, scaled and put on the display. (13.0ms, by the P4's scaler.)
- [x] Two 8 bit tile layers and the most sprites that VERA can draw, at 640 x 480, and at 320 x 240. (20.1ms, and 13.2ms.)
- [x] A dummy YM2151 : 8 channels of 4 operators, with envelopes, at 55,930 samples a second. And 16 PSG voices. (17.6% and 5.6% of a core.)

**Together**, which is the real answer :

- [x] The CPU at 8MHz with VERA writes queued, while core 1 draws the worst picture and the sound is made, for a minute. Counted : frames where the CPU was late, frames drawn, and internal RAM left. (None late. 57% drawn, and 95% of text. 64K left. The writes weren't queued, but went straight to video RAM.)
- [x] The same, with the sound on the other core. (The CPU has nothing to spare : up to 98% of core 0. So the sound is on core 1.)
- [x] The picture looked at by the owner : is 80 x 60 text readable, mixed or not? (Much the same, so the quicker : mixed, by the P4's scaler.)
- [x] **Done when** the figures are in `limits.md`, and the table below says what happens next. (Amber, then made faster : 91% of the worst 640 x 480 is drawn. On to phase 2.)

| Result, everything running | Then |
| --- | --- |
| **Green** : the worst CPU loop uses 70% of core 0 or less, and ordinary pictures are all drawn | Go on. Phase 2 |
| **Amber** : the CPU keeps 8MHz, but with less to spare, or drawing drops frames | Go on, but make it faster now, not in phase 12, and measure again. Sound moves to whichever core has room |
| **Red** : 8MHz isn't held by any of the loops | **Stop, and ask the owner.** |

70% leaves room for what isn't in the test : the VIA, SD card, SMC and `control.py`.

What can be tried, in this order, before calling it red : the pages used most in internal RAM ; VERA's port written inline, not by a call ; frames dropped sooner ; the sound at half the rate ; and last, translating 65C02 code to RISC-V as it runs. Slowing the CPU down is not on the list.

### 2. Framework and facts

- [x] The rest of `spec-next`'s framework copied and renamed, without its machine.
- [x] `hardware.md`, in full : every register of VERA, VIA, SMC, clock and YM2151, with reset values.
- [x] `sources.md` : where each fact came from, and what was copied from where.
- [x] The official emulator running here, and controlled by `x16compare.py`.
- [x] **Done when** an empty machine opens a window on the PC,
- [x] and starts on the board.

### 3. The machine : CPU, memory and I/O

- [x] The memory map, banks, and 512K or 2MB.
- [x] The frame loop, `SCANLINE`, and the interrupts.
- [x] Both VIAs, with their timers.
- [x] I2C, with the SMC and the clock behind it.
- [x] VERA's registers, its two ports with every step, and its video RAM. Nothing drawn yet.
- [x] **Done when** a test program checks each rule, and agrees with the official emulator or the difference is explained.

### 4. The debugger and control.py

- [x] The debugger : registers, disassembly, memory, step, breakpoint, banks, VERA's registers and video RAM.
- [x] `control.py` : files, reset, pause, registers, memory (as the CPU sees it, a bank, or video RAM), `type`, `screen`, `load`, `run`, `shot`, `bench`, `cores`.
- [x] The command line : `-prg`, `-type`, `-run`, `-headless`, `-frames`, `-screenshot`, `-control`, `-debug`.
- [x] **Done when** phase 3's test runs from `control.py`, on both.

### 5. Text and the keyboard : BASIC starts

This is the first real milestone.

- [x] Tile mode at 1 bit a pixel, both kinds of colour, and the palette.
- [x] Scaling, the border, and the active area.
- [x] The lines queued for core 1, as phase 1 decided.
- [x] The keyboard, through the SMC, with the X16's key numbers and every layout.
- [x] **Done when** BASIC starts in 80 x 60, a typed program runs, and all the screen modes are right, on the PC,
- [x] and on the board, at 8MHz : phase 1's figures again, from the real thing. (All seven loops hold it. Flat out : 15.5, 13.0, 13.4, 10.7, 10.7, 17.4 and 14.9MHz.)

### 6. Graphics

- [x] Tiles at 2, 4 and 8 bits, 8 and 16 pixels, flips, palette offsets, scrolling, every map size.
- [x] Bitmaps at 1, 2, 4 and 8 bits, 320 and 640 across.
- [x] Sprites : 4 and 8 bits, all sizes, flips, depth, and a simple limit on a line.
- [x] Changes from line to line (raster effects) : scrolling, colours, sprites, layers on and off. Not within a line, and not the screen mode.
- [x] The quick code for 320 x 240.
- [x] **Done when** random screens match a separate model written from VERA's source, and demos look the same as in the official emulator. (`x16demos.py` : 12 of 13 of the community's are the same to 0.01%, and 13 modes by `x16modes.py`. The other, `cc65-sprite`, has 16 sprites of 64 x 64 on a line : VERA only has time for 8, which is what we show. The official one shows them all.)

### 7. VERA FX

- [x] The cache, transparent writes, 16 bit hop, and nibbles.
- [x] The multiplier and accumulator.
- [x] Line, polygon and affine helpers.
- [x] **Done when** a test of each matches the official emulator or VERA's source, and FX demos work. (`tests/fx`, 8 of 8, and the 33 programs by FX's own author : `tests.md`. 7 differ from the official emulator, in their colours only, and for reasons in `limits.md` : ours is what VERA's source does.)

### 8. Pads and the mouse

- [x] Four SNES pads, from USB pads or the keyboard, read bit by bit through VIA 1.
- [x] The mouse, through the SMC, with its wheel.
- [x] **Done when** a game plays with a pad, and `MOUSE` works in BASIC. (`x16input.py` : 21 of 21 on the PC and the board, with a pretend pad and mouse and a small game in BASIC. The board sees the real pad too, but nobody has played with it yet.)

### 9. Storage

- [x] The shared directory : `LOAD`, `SAVE`, `DOS`, opening files, directories, and the block calls (`MACPTR`, `MCIOUT`). This is first, and the usual way.
- [x] The SD card, by SPI, from an image file. Functional : a transfer is done at once, and only the commands CMDR-DOS uses.
- [x] A new, empty image made from the menu, and by `sdimage.py`. (And by `-newsdcard`. From the menu : 128MB, which the ROM reads.)
- [x] The clock set from the PC or the network. Its memory kept in a file.
- [x] Cartridges : `.crt` and plain ROM files.
- [x] **Done when** the ROM's `dos.bas` and `dos_lfn.bas` tests pass with each, on both.

### 10. Sound

- [x] The PSG : four waveforms, volumes and panning. (`vera_sound.c`. 10 tests agree with the official emulator.)
- [x] The PCM FIFO, its rates, and its interrupt. It is emptied by the CPU's time, not the sound card's, so the interrupt is never late. (`x16_sound.c` has what the CPU sees, by its time. `tests/sound` : 5 of 5.)
- [x] The YM2151, written from its data sheet : operators, the eight ways to connect them, feedback, envelopes, LFO, noise, timers and the busy flag. (`ym2151`. 22 tests agree, and the timers and busy flag are in `tests/sound`.)
- [x] The mixture, at 48kHz, and mono on the board. (It is written. Mono is by the board's sound output, and hasn't been listened to there.)
- [x] **Done when** measured frequencies are right to 0.1%, envelopes and spectra match the official emulator's recordings, and music and samples play properly. The owner listens to it. (`x16sound.py`, 36 of 36, on the PC. The owner listened to the stress program on the board, 24th December 2026 : the tune plays, with its hi-hat, and PCM, YM2151 and PSG each turn on and off. Published music is for phase 14.)

### Asked for along the way

- [x] The FX ships flicker a lot on the board : find why, and stop it if it is ours. (It was. The drawing was up to 217 lines behind when they swapped screens and cleared the old one. It now catches up first, in spare time only : 0 lines behind, measured in 4 programs. The owner says it is better. What is left may be the tear these programs have on a real X16.)
- [x] Pictures with a border above and below drawn the quick way. (`TWOBIT` and `FOURBIT` : 59.5 frames a second drawn, not 30.)
- [x] The stress program, `tests/stress` : two layers, sprites, PCM, YM2151 and PSG, each switched by a key.
- [x] Frames skipped, as a percentage and a frame, on its panel.
- [x] A tune, in place of the noise.
- [x] VERA FX in it, on key 7.
- [x] The menu flashed as the highlight moved. (Only the rows that change are drawn now. It draws rightly on the board.)
- [x] `tests.md` : every program that was run successfully. (It is added to as they are.)

### 11. The menu

- [x] The menu itself, on Print Screen, over the display : resetting, NMI, speed, volume, network. (`menu.c`. It works on the PC.)
- [x] Load a program, a cartridge, a card image, the files' directory, 512K or 2MB. (All work on the PC. On the board the menu and its lists have been seen working.)
- [x] A new, empty card made from it.
- [x] Settings kept in a file, `x16.cfg`. (They are there after starting again.)
- [x] The picture : scaled, or 640 x 480 in the middle. (Right on the PC, by looking.)
- [x] The pads : which is which player. (A pretend pad 1, with player 1 as pad 2, is JOY(4), as it should be.)

### 12. Speed on the board

- [ ] A profile of real programs (`control.py profile`) : games, FX demos, music players.
- [x] A masked interrupt that is waiting no longer slows the CPU. (15.2MHz before, 21.1MHz after, on the board.)
- [ ] FX programs at 8MHz on the board. (Found on 24th December 2026 : `MARIO-KART` ran at 4.4MHz and `BUTTERFLY` at 7.0MHz. Now `BUTTERFLY` can do 9.9MHz, and `MARIO-KART` 7.7MHz. Since then `MARIO-KART` does 7.87MHz : the last 2% is put off to the end, as the owner asked, and may have to stay. Flat out, before the drawing was changed, the ships did 10.0 to 17.8MHz. The programs that draw once and stop can't be timed this way.)
- [ ] What is slow made faster, and anything that doesn't measure faster taken out.
- [ ] **Done when** every program tried holds 8MHz, and what is drawn is in `limits.md`.

### 13. The 65C816

- [x] `cpu65816` in the X16's memory map, chosen in the menu, needing a reset. Bank addresses above 0 behave as on the X16. (`x16_cpu.c`. Also `-c816`, the setting `c816`, and `control.py`'s link. The menu's line works, and is kept in the settings.)
- [x] Its tests, `tests/c816` : 12 of 12, on the PC and the board. The machine, FX and sound tests pass with it too, on the PC.
- [x] 8MHz with it, in the test loops : 8.0 to 10.7MHz flat out on the board. (6.6 to 8.4 before it had a jump table.)
- [x] The debugger's registers and disassembly. (All 256 opcodes, at both sizes, assemble back to the same bytes. Stopping, stepping, stepping over and breakpoints work in native mode, on the PC.)
- [x] **Done when** the ROM starts with it and finds it, a 65C816 program works, and its speed on the board is in `limits.md`. If 8MHz isn't held with it, that is a limit. The requirement is for the 65C02. (The KERNAL says it has one, on the board. The programs were our own tests : a published one is for phase 14.)

### 14. Compatibility

- [ ] A list of programs agreed with the owner : games, demos, tools, and music. On the PC, with pictures compared, then a selection on the board.
  - [x] The owner's choice so far : the Super Mario Kart and Wolfenstein 3D demos, Matt Heffernan's programs, and what is seen on YouTube.
  - [x] Loading into video RAM from the shared directory never ended : found by Chase Vault, and fixed. `x16dos.py` tests it.
  - [x] Chase Vault, Gyre & Gimble and the Super Mario Kart demo : compared on the PC, and run and played on the board at 8MHz.
  - [x] Chase Vault's start key : Enter is ignored when a pad is in port 1, by the game itself. Shown on the PC with a pretend pad.
  - [ ] Wolfenstein 3D and Word Slide on the board.
  - [x] `XMAS2020`, `MAKEWAVE` and `ZOOMTEXT` : why they stop. (They crash in the official emulator too. They are for the machine of 2020.)
  - [x] Dark Delve, Maelstrom and Moria8 (the owner's links) : their titles are the same as the official emulator's.
  - [ ] The same three on the board, played.
  - [ ] The owner's four files from the forum (5348, 5342, 5146, 5208) : the owner has to download them.
  - [x] XDOD, Alter Ego and BlastGrid (the owner's links) : the same as the official emulator's, on the PC.
  - [ ] The same three on the board, played.
  - [ ] Grid Guard : the owner has to download it, the site refuses scripts. Contra has no ready built program, and needs the NES cartridge's data.
  - [x] The owner's downloads, first 14, compared on the PC : all start, and look the same.
  - [x] Wolfenstein 3D, Soul Crystal, STNICCC and four of the films, on the PC. (STNICCC stops in both.)
  - [x] The last two, `ALBUQUERQUE` and the new year one, and Petaxian, on the PC.
  - [x] Grid Guard, Tomb of Anneis, Laserforce, TransportX16, Metal Gear and Tenebra (the owner's), on the PC.
  - [ ] A selection of the owner's downloads on the board.
  - [x] Second Reality on the board, all of it : it runs. What is slow is below.
  - [x] Second Reality's opening drew 30 of 60 frames : a border at the sides took the slow way. Quick now : 58.5 of 59.5.
  - [ ] BlastGrid's story scene, the same : 45 of 60, from 20. The rest of it.
  - [x] Quick paths for the other two kinds of turned picture : 4 bits into the cache, and 8 bits only read. (Second Reality's two slow scenes use the first. Over 100 million reads done both ways agree, and all 45 FX programs draw as before.)
  - [ ] Second Reality at 219-243 seconds (was 7.6MHz) and 469-493 (was 6.6MHz) : being measured again.
  - [ ] Short dips to 7.6MHz when core 0 isn't full, as it loads.
  - [x] `control.py` : a silence of 10 seconds ended the board's link. It now starts it again.
  - [x] Second Reality (the owner's link) : runs through on the PC.
  - [ ] More games, and music.

### 15. Documents

- [x] `README.md`, `gettingstarted.md`, and `limits.md`.
- [ ] `components/*.md`, `scripts/*.md`, and `aistatus.md` at the end.

### Later, if wanted

- [ ] The serial bus, and disk images. The UEXT connector's UART as a serial card. MIDI.

## Risks

- **Everything at once, on the board.** Each part has been shown to fit alone, or nearly. The total hasn't. Phase 1 is for this.
- **Drawing 640 x 480** is twice the lines of the earlier machines. Dropped frames are the likely limit, rather than a slow CPU.
- **The YM2151** is the largest new piece of work, and the hardest to check. Real programs use it a lot, so it can't be left out.
- **Internal RAM** may not hold two copies of video RAM beside the rest.
- **Uneven text at 1.5 times.** It can only be judged by looking.
- **Collisions** are not emulated, so programs that use them won't play properly.
- **The CPU counts whole instructions**, so writes in the middle of a line can be a few cycles out.
- **There is no real X16 here** to compare with.

## Decisions

Made :

- A twin, modelled on `spec-next`, for the ESP32-P4-PC and the PC.
- Code comes only from `/aux/claude`. Other code is for facts and validation.
- 8MHz on the board is a requirement, and is checked first.
- Drawing is on core 1.
- VERA and the file system are functional, not cycle exact, and can assume the common settings of the control registers.
- Sprite collisions are not emulated at all. Don't add them unless the owner asks.
- VERA's fundamentals don't change while a frame is drawn (the owner, 24th December 2026) : the screen mode, that is each layer's kind, depth, map and tile sizes and addresses, the scaling, and the active area. They are taken once, at the start of a frame, where that is quicker. Scrolling, colours, sprites, and which layers are on can still change from line to line.

Assumed, unless the owner says otherwise :

- The 65C02 is the CPU, and the 65C816 an option.
- Both an SD card image and a shared directory.
- The R49 ROM is built in, while this stays local.
- 2MB of banked RAM to start with, as it costs nothing here.

To be answered by phase 1 : which core makes the sound, whether one copy of video RAM is enough, and whether pixels are mixed.
