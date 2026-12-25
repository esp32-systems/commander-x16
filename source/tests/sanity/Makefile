include ../../environment/system.make
APPNAME = sanity
#
#       Klaus Dormann's tests, downloaded at the version the PC harness uses
#       (components/cpu65c02/test), built in as C arrays.
#
TESTS_VERSION = 7954e2dbb49c469ea286070bf46cdd71aeb29e4b
TESTS = $(ROOTDIR)../build/dormann-$(TESTS_VERSION)
TESTSOURCES = $(CURDIR)/tests_6502.c $(CURDIR)/tests_65c02.c $(CURDIR)/loops.c
RUNDEPS = $(TESTSOURCES)
include $(BUILDENVDIR)board.make

$(TESTS):
	git clone -q https://github.com/Klaus2m5/6502_65C02_functional_tests $(TESTS)
	git -C $(TESTS) checkout -q $(TESTS_VERSION)

$(CURDIR)/tests_6502.c: | $(TESTS)
	$(PYTHON) $(ROOTDIR)scripts/bin2c.py $(TESTS)/bin_files/6502_functional_test.bin $@ test6502

$(CURDIR)/tests_65c02.c: | $(TESTS)
	$(PYTHON) $(ROOTDIR)scripts/bin2c.py $(TESTS)/bin_files/65C02_extended_opcodes_test.bin $@ test65C02

#
#       The 65C02 programs.
#
$(CURDIR)/loops.c: loops.asm
	mkdir -p build
	64tass -q -b loops.asm -o build/loops.bin -L build/loops.lst
	$(PYTHON) $(ROOTDIR)scripts/bin2c.py build/loops.bin $@ loops

prepare: $(TESTSOURCES)
