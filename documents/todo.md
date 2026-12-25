# To do

Outstanding work only. **When something is done, take it out of here**, and tick its box in `development/plans.md` if it has one. As of 25th December 2026.

## On the PC

- More games, and music.
- The serial bus, a serial card and MIDI are not started : see "Later" in `development/plans.md`.

## On the board

**Only when the owner says that it can be used.**

- The ROM, which is now read from `/roms/x16/` on the SD card : starting with it, the list when it is missing, and `control.py roms`.
- Upload the latest version. The C128's display and storage changes have only been compiled for it.
- A profile of real programs (`control.py profile`), then make what is slow faster.
- `MARIO-KART` does 7.87MHz of 8. The owner said to leave it to the end.
- Second Reality at 219-243 seconds (was 7.6MHz) and 469-493 (was 6.6MHz) : measure them again.
- Short dips to 7.6MHz when core 0 isn't full, as Second Reality loads.
- BlastGrid's story scene : 45 of 60 frames.
- Wolfenstein 3D and Word Slide. Dark Delve, Maelstrom, Moria8, XDOD, Alter Ego and BlastGrid, played. A selection of the owner's downloads.
- Cartridges and NVRAM, NMI, the mouse's wheel, setting the clock, the network, `-rom`, `x16sound.py` and `x16modes.py`.
- `CONFIG_SPIRAM_XIP_FROM_PSRAM`, which the C128 uses, isn't turned on here. Try it, and keep it only if it measures faster.

## For the owner

- The four files from the forum (5348, 5342, 5146, 5208) have to be downloaded by hand.
