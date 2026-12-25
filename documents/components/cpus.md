# components/cpu65c02 and cpu65816 : the CPUs

Both are included by one C file, after macros that say how to read, write and get code, so memory is compiled into them. While one runs its registers are in locals, so the macros mustn't use `c02` or `c816`.

- `cpu65c02` passes Dormann's tests. It is in internal RAM on the board.
- `cpu65816` is too big for that, so runs from flash, and is only just quick enough : `limits.md`. It hasn't got `BBR`, `BBS`, `RMB` and `SMB`.
- The debugger (Scroll Lock) shows whichever is running. `CPU_DEBUGGER` in the Makefile includes it.
