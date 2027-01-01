# Sources

Where the facts in the emulator came from, and what was copied from where. **No code was copied from any source in the first table** : they were read to find out what the machine does, or run to compare with. Where they disagree, the first in the list is followed.

| Source | What was taken from it |
| --- | --- |
| VERA's source, https://github.com/X16Community/vera-module at `6e8bea6` (v48.0.1) | The registers and ports (`top.v`, `addr_data.v`), FX, lines and frames, interrupts, layers, sprites and their 798 clocks, PSG, PCM and SPI |
| The ROM's source, https://github.com/X16Community/x16-rom at `ac5356c5` | What the KERNAL expects : I2C, keys, the vectors' ROM bank, the shared directory's calls, cartridges, NVRAM |
| The programmer's guide, https://github.com/X16Community/x16-docs at `a6efd02` | The memory map, I/O addresses, the SMC's and clock's registers, the YM2151's busy time, FX's explanations |
| The SMC's firmware (`build/ref-x16-smc`) | What each of its commands does |
| Data sheets : R65C22, W65C02S, YM2151, MCP7940N | Those chips |
| The official emulator, https://github.com/X16Community/x16-emulator, release R49 | Run, to compare with, by `x16compare.py`, `x16modes.py`, `x16sound.py` and `x16demos.py`. Its README has the `.crt` file and the command line. **None of its code is used** |

The clones and downloads are in `build/`, which isn't kept.

## Where they differ

`limits.md` has where this emulator differs from the official one, on purpose : almost all are from VERA's source. Also :

- The official emulator's README has a cartridge's bank bytes at 288, in a header of 512. Its `makecart` puts them elsewhere, and that is followed (`x16_cartridge.c`).

## Programs run, and not kept

| | |
| --- | --- |
| https://github.com/visual-trials/X16-Hardware-Tests at `172f4dc` (MIT) | FX's author's tests and demos |
| https://github.com/Klaus2m5/6502_65C02_functional_tests at `7954e2d` | The CPU's tests. The sanity test's Makefile downloads them |
| https://github.com/X16Community/x16-demo and others | `validation.md` has those that were run |

## Code from elsewhere

Everything else is the owner's, or was written for this project. Copied from `/aux/claude` :

| Part | From |
| --- | --- |
| Build system, runtime, `common`, `display`, `usb`, `hid`, `keyboard`, `sound`, `storage`, `network`, `control`, and the debugger's screen | `spectrum-next` at `b77d58e` |
| The menu and settings : `menu.c`, `settings.c` | `spectrum-next`'s `next_menu.c` and `next_settings.c`, with new contents |
| `cpu65c02` | `c65-emulator` |
| The 65C02's disassembler | `old/creativision-plus` |
| `cpu65816` | `old/x65` |
| `via` | `eloise` |

Those have these parts, that others wrote :

| | |
| --- | --- |
| `source/shared/systems/display/src/lt8912b.c`, `esp_lcd_lt8912b.h` | Espressif's HDMI bridge driver, Apache 2.0 (`LICENSE.lt8912b`) |
| `source/shared/systems/common/src/font.c` | The debugger's and menu's font, from the Neo6502 firmware, MIT |
| `source/shared/systems/storage/src/usbkey.c` | By Veselin Sladkov and the owner. It has no licence notice |
| TinyUSB, ESP-IDF, esp_codec_dev | Downloaded when building |

The X16's ROM, R49, isn't in the repository, or built in : `../roms.md`. It is **not free to publish** : `plans.md`, "The ROM".

## The licence

**MIT** (`LICENSE`), with the parts by others in `NOTICE`. On 25th December 2026 the code was compared with xemu's own source, as some of the C128's is from it : there is none here.
