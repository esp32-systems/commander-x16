# components/vera : the video chip

Written from what VERA's source, v48.0.1, says it does.

- **`vera.c`** : the registers and ports. A port fetches ahead : the next read gives the byte that was there when its address was set or used.
- **`vera_draw.c`** : each layer is drawn into a line of its own, in whole tiles, and they are put together from the bottom. What kind each layer is, and where, is taken once a frame. Only scrolling, the colours' offset, and which layers are on are looked at for each line.
- **`vera_fx.c`** : an access's steps are all done at once, in the hardware's order, as the CPU can't see between them.
- **`vera_sound.c`** : the PSG and PCM. The noise is any random number.
- **`palette.c`** : the colours it starts with.

Sprite collisions aren't emulated, as the owner asked.
