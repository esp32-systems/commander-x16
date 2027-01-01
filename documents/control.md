# control.py

`source/scripts/control.py` controls the emulator from a PC, while it runs. It is the same for all of these emulators. What is only for this one is in `machine.py`, beside it.

- **The board** is controlled through its USB-C port, the one that it is programmed by. It needs pyserial (`pip install pyserial`). `--port` is for a port that isn't /dev/ttyACM0. The board's log is off while it talks.
- **The PC version** has to have been started with `-control`. Then use `-r`, or `--port tcp:localhost:<port>` for another port.

```
python3 source/scripts/control.py <command> ...         the board
python3 source/scripts/control.py -r <command> ...      the PC version
```

`-h` lists the commands. `-t <seconds>` is how long `run` waits, and `-v` shows what is sent.

Numbers are in hex (`$` or `0x` may go before them, `#` for decimal), but counts of frames and seconds are in decimal.

## Files

| Command | What it does |
| --- | --- |
| `ls [dir]` | list the storage (SD card) |
| `get <file> [local]` | copy a file from the storage |
| `put <local> ... [file\|dir/]` | copy a file to the storage, or several into a directory |
| `rm <file> ...` | delete files, or empty directories |
| `mv <old> <new>` | rename a file |
| `mkdir <dir>` | make a directory |
| `image <local> [file]` | copy a card image, but not its empty parts (default /software/commander-x16/card.img) |
| `roms [local dir]` | put the ROMs in /systems/roms/commander-x16 (from build/roms/commander-x16) |

## Disks, tapes and cartridges

| Command | What it does |
| --- | --- |
| `cart [name \| -]` | what cartridge is in, or change it, and restart |
| `disk` | what device 8 is |
| `disk shared [dir]` | a directory of the storage (default all of it), and reset |
| `disk card <image>` | an SD card image, and reset |
| `disk new <image> <megabytes>` | an empty one (64 to 2047), and reset |

## The machine

| Command | What it does |
| --- | --- |
| `reset [cold]` | reset, as the reset key, or as turning it off and on |
| `pause` | stop it |
| `resume` | and let it go on |
| `run <frames>` | run that many frames (in decimal), then pause |
| `status` | paused or not, and the frame count |
| `speed [n]` | show or set the speed : 1-16 times, 0 flat out |
| `bench [seconds]` | run flat out for a time (default 10) : its speed |
| `cores [seconds] [speed]` | what each core is doing (default : 10 seconds, real speed) |
| `sound` | what was played in the last 10ms |
| `network` | its state, and its address |
| `profile [core] [lines]` | where the board's time goes, by function or line, over 2 seconds |

## Memory and registers

| Command | What it does |
| --- | --- |
| `peek [bank <n> \| rom <n> \| video] <address> [count]` | show memory, as the CPU sees it ; bank : a bank of its RAM ; rom : a bank of its ROM ; video : the VERA's |
| `poke [bank <n> \| rom <n> \| video] <address> <byte> ...` | change memory |
| `regs [reg=value ...]` | show the registers, or change them (A X Y S P PC RAM ROM) |
| `load <local> [address] [go]` | put a program from the PC in memory, and start it there |

## Keys and joysticks

| Command | What it does |
| --- | --- |
| `key <keys> ...` | press keys, one after another. Those joined with + go together (ctrl+shift+a) ; scroll is the debugger's |
| `type <text>` | type it ; \n is RETURN |
| `nmi` | send the CPU a non maskable interrupt |

## The picture

| Command | What it does |
| --- | --- |
| `shot [local]` | save the display, as a PNG file (default shot.png), or a .ppm |
| `screen` | the text on the screen |

Old words that still work : `bank` (peek bank), `cartridge` (cart), `text` (screen), `vpeek` (peek video), `vpoke` (poke video).

A script can use it too : `import control`, `link = control.Link("tcp:localhost:6565")`, then `control.Run(link,[ "type","hello\n" ])`.
