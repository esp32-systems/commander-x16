# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      Makefile
#       Purpose :   The stress test : makes build/stress.prg, and runs it.
#       Date :      24th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       make            assemble it
#       make run        and run it on the PC
#       make board      and run it on the board, by control.py
#
#       source/scripts/x16stress.py then tries each of its options, and prints the figures.
#
ROOT = ../../..
PROGRAM = $(ROOT)/build/stress.prg

$(PROGRAM): stress.asm
	64tass -q --cbm-prg $< -o $@

run: $(PROGRAM)
	$(ROOT)/build/x16 -prg $(PROGRAM) -run

board: $(PROGRAM)
	python3 $(ROOT)/source/scripts/control.py reset
	sleep 4
	python3 $(ROOT)/source/scripts/control.py load $(PROGRAM)
	python3 $(ROOT)/source/scripts/control.py type 'sys2064\n'

.PHONY: run board
