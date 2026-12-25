include ../environment/system.make
APPNAME = x16
CPU_DEBUGGER = 1
RUNDEPS = $(CURDIR)/rom.c
include $(BUILDENVDIR)board.make

$(CURDIR)/rom.c: $(ROOTDIR)../documents/reference/rom.bin
	$(PYTHON) $(ROOTDIR)scripts/bin2c.py $< $@ x16_rom

prepare: $(CURDIR)/rom.c
