# ROMs

The X16 needs one. It isn't in the repository, or built in.

## Where they go

**`/systems/roms/commander-x16/` on the SD card**, each as a file of its own, with the name it has below. Download them, make the two directories, and put them there. There is nothing to build or join.

- If any is missing, or is the wrong size, the display lists it. It starts by itself when they are all there.
- Or fetch them on the PC (below), and send them to a board that is running, even one that is waiting for them : `python3 source/scripts/control.py roms`.
- **On the PC** the "SD card" is the `-storage` directory, so it is `systems/roms/commander-x16/` in that. If they aren't there, `build/roms/commander-x16/`, beside the program, is looked in. That is where `getroms.py` puts them.

## What is needed

| File | Bytes | What it is | SHA-256 |
| --- | --- | --- | --- |
| `rom.bin` | 262144 | Release R49 : KERNAL, BASIC, CMDR-DOS and the rest | `b81654cc8c87ed96e3ffc7c8e7c312c9f3b7b870c7bb34de61e61eac931b819a` |

## Getting it

From the X16's own project, https://github.com/X16Community/x16-rom/releases/tag/r49 : `Release.R49.ROM.Image.zip` (SHA-256 `95b4e3566fa44f23dda9c8295b18a5fa9ea297e5db49dc978ae241e6114e39aa`).

Take `rom.bin` out of it, and put it in the directory above. Or this does it, to `build/roms/commander-x16`, and checks it :

```
python3 source/scripts/getroms.py
```

The official emulator's R49 download, https://github.com/X16Community/x16-emulator/releases/tag/r49, has the same one. Both were compared on 25th December 2026. Use R49, not the `master` branch.

## May it be published?

No. The KERNAL is Commodore's and the BASIC Microsoft's. The X16 project's licence is to use them "in the context of the X16 computer" : its `LICENSE.md`.

## Checking

```
sha256sum <file>
```
