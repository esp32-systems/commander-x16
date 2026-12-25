#
#       The CPU part of tests/sanity, with the 65C816. "make upload" in tests/sanity first : it
#       makes loops.c and the tests.
#
idf_component_register(SRCS ../sanity/main.c ../sanity/machine.c ../sanity/map_region.c ../sanity/cpuloops.c
                            ../sanity/loops.c ../sanity/tests_6502.c ../sanity/tests_65c02.c
                       INCLUDE_DIRS ../sanity
                       REQUIRES components)
target_compile_definitions(${COMPONENT_LIB} PRIVATE SANITY816)
