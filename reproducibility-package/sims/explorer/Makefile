# Exhaustive interleaving explorer (host build). From this directory:
#   make            build pn_explore
#   make selftest   build with the pack/unpack self-test and run small searches
CC     ?= cc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra
LIB    := ../../lib
INC    := -I$(LIB) -I$(LIB)/host_stubs

pn_explore: pn_explore.c nets.h $(LIB)/edg_pn.c $(LIB)/edg_pn.h $(LIB)/edg.c $(LIB)/edg.h
	$(CC) $(CFLAGS) $(INC) pn_explore.c $(LIB)/edg_pn.c $(LIB)/edg.c -o $@

pn_explore_selftest: pn_explore.c nets.h $(LIB)/edg_pn.c $(LIB)/edg.c
	$(CC) $(CFLAGS) -DPACK_SELFTEST $(INC) pn_explore.c $(LIB)/edg_pn.c $(LIB)/edg.c -o $@

selftest: pn_explore_selftest
	./pn_explore_selftest fork-join release
	./pn_explore_selftest sensor-choice release*
	./pn_explore_selftest mutex-idle offer
	./pn_explore_selftest --max=200000 kitting release*

clean:
	rm -f pn_explore pn_explore_selftest
.PHONY: selftest clean
