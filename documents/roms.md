# ROMs

One, which is built in, from `documents/reference/rom.bin`. It isn't in the repository.

| File | Bytes | What it is | SHA-256 |
| --- | --- | --- | --- |
| `rom.bin` | 262144 | Release R49 : KERNAL, BASIC, CMDR-DOS and the rest | `b81654cc8c87ed96e3ffc7c8e7c312c9f3b7b870c7bb34de61e61eac931b819a` |

## Getting it

From the X16's own project, https://github.com/X16Community/x16-rom/releases/tag/r49 : `Release.R49.ROM.Image.zip` (SHA-256 `95b4e3566fa44f23dda9c8295b18a5fa9ea297e5db49dc978ae241e6114e39aa`).

```
mkdir -p documents/reference
curl -L -o /tmp/r49.zip https://github.com/X16Community/x16-rom/releases/download/r49/Release.R49.ROM.Image.zip
unzip -j /tmp/r49.zip '*rom.bin' -d documents/reference
```

The official emulator's R49 download, https://github.com/X16Community/x16-emulator/releases/tag/r49, has the same one. Both were compared on 25th December 2026. Use R49, not the `master` branch.

## May it be published?

No. The KERNAL is Commodore's and the BASIC Microsoft's. The X16 project's licence is to use them "in the context of the X16 computer" : its `LICENSE.md`.

## Checking

```
sha256sum <file>
```
