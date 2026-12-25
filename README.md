# Commander X16 emulator

An emulator of the [Commander X16](https://www.commanderx16.com/), for the Olimex ESP32-P4-PC (HDMI, USB keyboard, SD card), and for a PC. Both are the same code. It is in C, with Python scripts.

It has a 65C02 or 65C816 at 8MHz, 512K or 2MB of banked RAM, VERA (layers, sprites, FX, PSG, PCM), the YM2151, four pads, a mouse, cartridges, and SD card images. The CPU's speed and the frame rate, 59.5 a second, are the real ones.

| Start with | |
| --- | --- |
| `documents/gettingstarted.md` | Building it, running it, and its menu |
| `documents/limits.md` | What is different from a real X16, and its speeds |
| `documents/tests.md` | Programs that have been run |
| `documents/hardware.md` | The X16's hardware |
| `documents/sources.md` | Where facts and code are from |
| `documents/plan.md`, `aistatus.md` | What is done, and for whoever works on it next |

The X16's ROM, which is built in, isn't free to publish : see `documents/sources.md`.
