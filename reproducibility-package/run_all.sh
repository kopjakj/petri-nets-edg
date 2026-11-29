#!/usr/bin/env bash
# Reproduce every result of the package, in about 20 minutes.
#
#   export FREERTOS_KERNEL_PATH=/abs/path/FreeRTOS-Kernel   (Raspberry Pi fork, 4f7299d)
#   export PICO_SDK_PATH=/abs/path/pico-sdk                 (only for STEP=firmware)
#   bash run_all.sh                 unit tests, explorer, FreeRTOS, trace replay
#   STEPS="firmware emulator" bash run_all.sh   also rebuild firmware / rerun emulator
#
# Steps: unit explorer freertos traces tables firmware emulator.
# Each step writes its own results folder (see README.md).
set -euo pipefail
cd "$(dirname "$0")"
STEPS=${STEPS:-"unit explorer freertos traces tables"}
for step in $STEPS; do
    echo "=== $step"
    case $step in
    unit)     make -s -C lib/test
              make -s -C samples/03-grouped-offers check ;;
    explorer) bash sims/explorer/run_explore.sh ;;
    freertos) bash rtos/run_freertos.sh ;;
    traces)   python3 sims/emulator/verify_traces.py
              node sims/emulator/check_kitting.js sims/emulator/results/emu_kitting_trace.txt | tail -1 ;;
    tables|paper) python3 paper/make_tables.py ;;
    firmware) cmake -S pico -B build-sim -G Ninja -DEDG_TARGET=sim -DPICO_NO_PICOTOOL=1 -DCMAKE_BUILD_TYPE=Release
              cmake --build build-sim
              cmake -S pico -B build-hw -G Ninja -DEDG_TARGET=hw -DPICO_NO_PICOTOOL=1 -DCMAKE_BUILD_TYPE=Release
              cmake --build build-hw ;;
    emulator) bash sims/emulator/run_emulator.sh "${BIN:-pico/binaries}" ;;
    *) echo "unknown step $step" >&2; exit 2 ;;
    esac
done
echo "all steps passed"
