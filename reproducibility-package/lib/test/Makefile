# Unit tests of the EDG-PN pure cores:  make -C lib/test
CC     ?= cc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra
pn_unit: pn_unit.c ../edg_pn.c ../edg_pn.h ../edg.c ../edg.h
	$(CC) $(CFLAGS) -I.. -I../host_stubs pn_unit.c ../edg_pn.c ../edg.c -o $@
	./pn_unit
clean:
	rm -f pn_unit
.PHONY: clean
