# Commander X16 emulator

An emulator of the [Commander X16](https://www.commanderx16.com/), for the Olimex ESP32-P4-PC (HDMI, USB keyboard, SD card), and for a PC. Both are the same code. It is in C, with Python scripts.

It has a 65C02 or 65C816 at 8MHz, 512K or 2MB of banked RAM, VERA (layers, sprites, FX, PSG, PCM), the YM2151, four pads, a mouse, cartridges, and SD card images. The CPU's speed and the frame rate, 59.5 a second, are the real ones.

| Start with | |
| --- | --- |
| `documents/usage.md` | Building it, running it, and its menu |
| `documents/roms.md` | The ROMs it needs, and where to get them |
| `documents/limits.md` | What is different from a real X16, and its speeds |
| `documents/todo.md` | What is still to be done |
| `documents/enhancements.md` | What it has that a real one doesn't |
| `documents/validation.md` | Programs that have been run |
| `documents/development/hardware.md` | The X16's hardware |
| `documents/development/sources.md` | Where facts and code are from |
| `documents/components` | Each part of the emulator |
| `documents/development/tests.md` | The scripts, and the tests |
| `documents/development/changes.md`, `plans.md`, `aistatus.md` | What is done, and for whoever works on it next |

The X16's ROM isn't here, as it isn't free to publish : `documents/roms.md` says where to get it, and where it goes.
