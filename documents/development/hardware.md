# The hardware

What the Commander X16 has, as this emulator needs it. Where each fact came from is in `sources.md`, and what isn't emulated, or differs, in `limits.md`. Bits are written 7 to 0.

## Timing

| | |
| --- | --- |
| CPU | 65C02 (or 65C816) at 8MHz |
| VERA | 25MHz : 800 clocks a line, 525 lines a frame, 480 of them shown |
| So | **256 CPU cycles a line, 134,400 a frame**, 59.52 frames a second |
| Vertical blank interrupt | As line 480 starts |
| PSG, and the fastest PCM | 48,828 samples a second (25MHz / 512) |
| YM2151 | 3.58MHz, 55,930 samples a second (a 64th) |

## Memory

| Addresses | |
| --- | --- |
| `$0000` | The RAM bank. 0 after a reset. Reads back |
| `$0001` | The ROM bank. 0 after a reset. Reads back |
| `$0002-$9EFF` | Fixed RAM |
| `$9F00-$9FFF` | Input and output |
| `$A000-$BFFF` | A RAM bank, of 8K : 64 of them (512K), or 256 (2MB) |
| `$C000-$FFFF` | A ROM bank, of 16K : 0-31 are the system's, 32-255 a cartridge's |

As the CPU reads an interrupt's vector (IRQ, NMI or `BRK`), the board selects ROM bank 0, and it stays. `$0001` doesn't change, so an interrupt routine puts the bank back by writing what it reads there.

### Input and output

| Addresses | |
| --- | --- |
| `$9F00-$9F0F` | VIA 1 : I2C, the pads, the serial bus |
| `$9F10-$9F1F` | VIA 2 : the user port |
| `$9F20-$9F3F` | VERA |
| `$9F40`, `$9F41` | YM2151 : the register, and its data |
| `$9F60-$9FFF` | Expansion cards. Nothing here |

This emulator has its own figures at `$9FA0-$9FAF`, for the stress test. A real X16 has nothing there.

## VERA

128K of video RAM, that the CPU only sees through two ports. The top of it is also written to other things :

| Video RAM | |
| --- | --- |
| `$1F9C0-$1F9FF` | PSG : 16 voices of 4 bytes |
| `$1FA00-$1FBFF` | 256 colours of 2 bytes : green and blue, then red |
| `$1FC00-$1FFFF` | 128 sprites of 8 bytes |

Those can only be written. Reading gives what was last written to video RAM there.

### Its registers

All are 0 after a reset, unless it says so. Bit 7 of `$9F25` resets it.

| Address | | |
| --- | --- | --- |
| `$9F20`, `$9F21` | ADDRx_L, _M | The address of the port that ADDRSEL chooses, bits 0-15 |
| `$9F22` | ADDRx_H | 7-4 step, 3 step down, 2 nibble step (FX), 1 nibble (FX), 0 the address's bit 16 |
| `$9F23`, `$9F24` | DATA0, DATA1 | Read or write there, then step. What is read was fetched when the address was last changed |
| `$9F25` | CTRL | 7 reset, 6-1 DCSEL, 0 ADDRSEL |
| `$9F26` | IEN | 7 the interrupt line's bit 8, 6 (read) the line's bit 8, 3 AFLOW, 2 SPRCOL, 1 LINE, 0 VSYNC |
| `$9F27` | ISR | 7-4 collisions, 3-0 as IEN. Writing 1s clears 2-0. AFLOW goes when the buffer is a quarter full |
| `$9F28` | IRQLINE_L, SCANLINE_L | Written, the line to interrupt at. Read, the line being shown |
| `$9F29-$9F2C` | | By DCSEL, below |
| `$9F2D` | L0_CONFIG | 7-6 map height, 5-4 map width (32, 64, 128, 256), 3 T256C, 2 bitmap, 1-0 depth (1, 2, 4, 8 bits) |
| `$9F2E` | L0_MAPBASE | The address, bits 16-9 |
| `$9F2F` | L0_TILEBASE | 7-2 the address, bits 16-11, 1 tiles 16 high, 0 tiles 16 wide (a bitmap : 640 wide, not 320) |
| `$9F30-$9F33` | L0_HSCROLL, VSCROLL | 12 bits each. For a bitmap, bits 11-8 of HSCROLL are the colours' offset |
| `$9F34-$9F3A` | L1 | The same, for layer 1 |
| `$9F3B` | AUDIO_CTRL | 7 written, empty the buffer ; read, it is full. 6 it is empty. 5 16 bit, 4 stereo, 3-0 volume |
| `$9F3C` | AUDIO_RATE | 0-128 : 128 is 48,828 a second, 0 stops it |
| `$9F3D` | AUDIO_DATA | Into the buffer, of 4K |
| `$9F3E` | SPI_DATA | Written, a byte is exchanged with the SD card. Read, the one that came |
| `$9F3F` | SPI_CTRL | 7 busy, 2 reading sends another $FF, 1 slow, 0 select the card |

The steps are 0, 1, 2, 4, 8, 16, 32, 64, 128, 256, 512, 40, 80, 160, 320 and 640.

| DCSEL | `$9F29` | `$9F2A` | `$9F2B` | `$9F2C` |
| --- | --- | --- | --- | --- |
| 0 | DC_VIDEO : 6 sprites on, 5 layer 1, 4 layer 0, 1-0 output (0 none, 1 VGA) | DC_HSCALE, 128 after a reset : pixels to step, in 128ths | DC_VSCALE, 128 | DC_BORDER, a colour |
| 1 | DC_HSTART, in fours | DC_HSTOP, 160 | DC_VSTART, in twos | DC_VSTOP, 240 |
| 2 | FX_CTRL | FX_TILEBASE | FX_MAPBASE | FX_MULT |
| 3 | FX_X_INCR_L | _H | FX_Y_INCR_L | _H |
| 4 | FX_X_POS_L | _H | FX_Y_POS_L | _H |
| 5 | FX_X_POS_S | FX_Y_POS_S | FX_POLY_FILL_L (read) | _H (read) |
| 6 | FX_CACHE_L. Read : clear the accumulator | _M. Read : accumulate | _H | _U |
| 63 | "V" | The version : 48 | 0 | 1 |

Registers from DCSEL 2 up, unless it says so, can only be written. Reading one gives the version, as 63 does. FX_CTRL can be read.

### FX

| | |
| --- | --- |
| FX_CTRL | 7 0s aren't written, 6 the cache is written 4 bytes at a time, 5 reading fills the cache, 4 one byte of it is written, 3 port 1 hops, 2 4 bit pixels, 1-0 mode : none, line, polygon, affine |
| FX_TILEBASE | 7-2 the address, bits 16-11, 1 clip : outside the map is tile 0, 0 2 bit polygons |
| FX_MAPBASE | 7-2 the address, bits 16-11, 1-0 the map is 2, 8, 32 or 128 tiles wide and high |
| FX_MULT | 7 clear the accumulator, 6 accumulate, 5 subtract, 4 multiply, 3-1 where in the cache is next, 0 only change between two bytes |

Positions are 11 bits and a 512th. Increments are signed, 6 bits and a 512th, or 32 times that if their top bit is set.

### A sprite

| Byte | |
| --- | --- |
| 0, 1 | The address, bits 12-5 and 16-13. Bit 7 of byte 1 is 8 bit colours, not 4 |
| 2, 3 and 4, 5 | X and Y, 10 bits |
| 6 | 7-4 collision mask, 3-2 depth (0 off, 1 behind, 2 between the layers, 3 in front), 1 flip vertically, 0 horizontally |
| 7 | 7-6 height, 5-4 width (8, 16, 32, 64), 3-0 the colours' offset |

They are drawn within 798 clocks a line, shared with fetching. Those that don't fit aren't seen. Of two at the same depth, the lower number is in front.

### A PSG voice

| Byte | |
| --- | --- |
| 0, 1 | Frequency : 48,828Hz / 131,072 each |
| 2 | 7 right, 6 left, 5-0 volume |
| 3 | 7-6 pulse, sawtooth, triangle, noise, 5-0 pulse width |

## The VIAs

Two 65C22s. A reset clears all of their registers but the timers and the shift register. Their interrupts go to IRQ.

| | |
| --- | --- |
| 0, 1 | Port B, port A |
| 2, 3 | Their directions : 1 is out |
| 4-7 | Timer 1 : counter, then latch |
| 8, 9 | Timer 2 |
| `$A` | Shift register |
| `$B`, `$C` | ACR and PCR |
| `$D`, `$E` | IFR and IER |
| `$F` | Port A, without handshaking |

VIA 1's pins :

| | |
| --- | --- |
| PA0, PA1 | I2C data and clock |
| PA2, PA3 | The pads' latch and clock |
| PA4-PA7 | The pads' data : 3, 2, 1, 0 |
| PB3-PB7 | The serial bus. Nothing is on it |

## On I2C

| Address | |
| --- | --- |
| `$42` | The SMC, that has the power, keyboard and mouse |
| `$50-$57` | A cartridge's memory |
| `$6F` | The clock, an MCP7940N |

### The SMC

It says it is version 48.1.0.

| Command | |
| --- | --- |
| `$01` | Write 0 : power off. Else reset |
| `$02`, `$03` | Reset, NMI |
| `$05` | The activity light |
| `$07` | Read a key : its number, with bit 7 when it is let go. 0 if there isn't one |
| `$08` | Echo : reads what was written |
| `$18`, `$19`, `$1A` | A keyboard command's status, and sending one of 1 or 2 bytes |
| `$20`, `$22` | The mouse's kind : 0, 3 with a wheel, 4 with more buttons |
| `$21` | Read the mouse : 3 bytes, or 4 with a wheel |
| `$30-$32` | Its version |
| `$40-$43` | The command used when none is given, then keys, the mouse, or both |

### The clock

| Register | |
| --- | --- |
| `$00-$06` | Seconds (7 is running), minutes, hours, day of the week (5 is running), day, month, year : in BCD |
| `$07-$1F` | Control, alarms and power failure. Only kept |
| `$20-$3F` | Memory a battery keeps, for programs |
| `$40-$5F` | The same, for the KERNAL's settings |

## The YM2151

Write a register's number to `$9F40`, then its data to `$9F41`. Reading `$9F41` gives the status : 7 busy, 1 timer B, 0 timer A. It is busy for about 150 CPU cycles after data, and ignores more until then.

| Register | |
| --- | --- |
| `$01` | 1 holds the LFO at its start |
| `$08` | Key on : 6-3 the operators (C2, M2, C1, M1), 2-0 the channel |
| `$0F` | Noise : 7 on, 4-0 frequency |
| `$10-$12` | Timer A (10 bits), timer B |
| `$14` | 7 CSM, 5-4 clear the timers' flags, 3-2 their interrupts, 1-0 start them |
| `$18`, `$19`, `$1B` | LFO : frequency, depth (7 for pitch, else volume), 1-0 shape |
| `$20-$27` | A channel : 7 right, 6 left, 5-3 feedback, 2-0 how its operators connect |
| `$28-$2F`, `$30-$37` | Note, and fraction (7-2) |
| `$38-$3F` | 6-4 pitch, 1-0 volume : what the LFO does |
| `$40-$5F` | An operator : 6-4 DT1, 3-0 MUL |
| `$60-$7F` | 6-0 total level, 0 the loudest |
| `$80-$9F` | 7-6 key scale, 4-0 attack |
| `$A0-$BF` | 7 LFO volume, 4-0 first decay |
| `$C0-$DF` | 7-6 DT2, 4-0 second decay |
| `$E0-$FF` | 7-4 first decay's level, 3-0 release |

Operators are in the order M1, M2, C1, C2, 8 channels of each. All registers are 0 after a reset.
