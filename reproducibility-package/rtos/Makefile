# The EDG-PN task layer under the FreeRTOS POSIX/Linux port.
#   make FREERTOS_KERNEL_PATH=/abs/path/FreeRTOS-Kernel
#   FIRINGS=10000 bash run_freertos.sh
CC     ?= cc
CFLAGS ?= -std=c11 -O2 -Wall -Wextra
LIB    := ../lib
FREERTOS_KERNEL_PATH ?= $(error set FREERTOS_KERNEL_PATH to the FreeRTOS kernel)
KERNEL := $(FREERTOS_KERNEL_PATH)
PORT   := $(KERNEL)/portable/ThirdParty/GCC/Posix
POSIX_SOURCES := $(KERNEL)/tasks.c $(KERNEL)/queue.c $(KERNEL)/list.c \
	$(KERNEL)/portable/MemMang/heap_3.c $(PORT)/port.c $(PORT)/utils/wait_for_event.c
INC := -Iposix -I$(LIB) -I$(KERNEL)/include -I$(PORT) -I$(PORT)/utils -I$(LIB)/host_stubs

pn_freertos: pn_freertos.c ../sims/explorer/nets.h $(LIB)/edg_pn.c $(LIB)/edg_pn.h $(LIB)/edg.c posix/FreeRTOSConfig.h posix/shim.h
	$(CC) $(CFLAGS) $(INC) -pthread -include posix/shim.h -c $(LIB)/edg_pn.c -o pn_posix_petri.o
	$(CC) $(CFLAGS) $(INC) -pthread -include posix/shim.h -c $(LIB)/edg.c -o pn_posix_gate.o
	$(CC) $(CFLAGS) $(INC) -D_DEFAULT_SOURCE -pthread pn_freertos.c pn_posix_petri.o pn_posix_gate.o \
		$(POSIX_SOURCES) -o $@
	rm -f pn_posix_petri.o pn_posix_gate.o

clean:
	rm -f pn_freertos pn_posix_petri.o pn_posix_gate.o
.PHONY: clean
