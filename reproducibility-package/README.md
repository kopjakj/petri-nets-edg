# Running Petri Nets on Event-Driven Software Gates — reproducibility package

Runtime library, simulations, archived FreeRTOS host runs, Pico firmware and
table-generation scripts for the accompanying research article. The
implementation changelog is in `error_fixed.md`.

| Folder | Contents |
|---|---|
| `paper/` | Table generator and its archived LaTeX output |
| `lib/` | The runtime: EDG gate library and the Petri-net layer, unit tests |
| `sims/` | Exhaustive interleaving explorer (`explorer/`) and RP2040 emulator runs (`emulator/`) |
| `rtos/` | The task layer under the FreeRTOS POSIX/Linux port |
| `pico/` | RP2040/RP2350 firmware: sources, images, build logs |
| `error_fixed.md` | Errors found and fixed in this version, with evidence |
| `run_all.sh` | Re-runs everything |

## Grouped offers for concurrent transitions

The optional [grouped-offer example](samples/03-grouped-offers/README.md)
routes competing consumers through a local choice gate. It uses the v2 place
and EDG gate cores. Source is in `lib/edg_pn_choice.{c,h}`. Run
`make -C samples/03-grouped-offers run concurrent check` on Linux.
The manuscript describes the grouped protocol in Section 5 and reports the
grouped host checks and handshake searches in Section 7.2. The larger campaign
and its records are in the [public repository](https://github.com/kopjakj/petri-nets-edg/tree/35bd831/validation).

## Requirements

Linux, a C11 compiler, GNU Make, Python 3, Node.js 22 and npm (emulator),
and for the firmware CMake, Ninja, an Arm GNU
toolchain, the Pico SDK and the Raspberry Pi fork of the FreeRTOS kernel
(commit `4f7299d`). The recorded firmware was built with Pico SDK 2.1.1 and
arm-none-eabi-gcc 16.2.0 (`pico/build_logs/`).

## Reproduce

```sh
export FREERTOS_KERNEL_PATH=/abs/path/FreeRTOS-Kernel
bash run_all.sh                          # unit tests, explorer, FreeRTOS, trace replay, tables (~20 min)
export PICO_SDK_PATH=/abs/path/pico-sdk
STEPS="firmware emulator" bash run_all.sh   # rebuild firmware, rerun the emulator
```

Each part can also run alone (commands below). All limits are short on
purpose: explorer searches stop at 2,000,000 states (marked INCOMPLETE),
FreeRTOS runs target 10,000 firings or time out after 500 ms without a firing;
the recorded closed-model emulator runs last 12 simulated seconds.

## The protocol in one paragraph

A place offers one token at a time to one consumer transition (round robin).
A transition's *release input* is its only input place that is shared with
other transitions (`edg_pn_auto_release()` sets it from the wiring). Offers
from it arrive as `(true, init)`; the transition fires at once if all its other
offers are present, otherwise it gives the offer back with `(false, init)`
(release). The place then offers to the next consumer that has not released;
when all have, it stops. A transition whose other offers become complete sends
`(true, init)` to its release input (request), which restarts the offers.
Initialization is one `(false, init)` per place followed by deposits.
Under the manuscript's startup, delivery and counter assumptions, every
firing is legal. The release-and-request guarantee against premature
quiescence applies to closed nets with at most one shared input per
transition. The supplied anonymous implementation keeps all offers at
transitions with more than one shared input, where split offers can stall.

---

## File index

### Top level

| File | Description | Usage |
|---|---|---|
| `README.md` | This file. | Read first. |
| `error_fixed.md` | Every error fixed in v2: runtime, simulations, paper; remaining limits. | Read second. |
| `run_all.sh` | Runs the steps `unit explorer freertos traces tables` (default) and optionally `firmware emulator`. | `bash run_all.sh`, `STEPS="..." bash run_all.sh` |
| `REPRO_CHECKSUMS.txt` | SHA-256 of every file. | `sha256sum -c REPRO_CHECKSUMS.txt` |

### `paper/`

| File | Description | Usage |
|---|---|---|
| `generated_tables.tex` | Archived LaTeX macros for the validation tables. **Do not edit.** | `python3 paper/make_tables.py` |
| `make_tables.py` | Reads `sims/explorer/results/` and `sims/emulator/results/`, writes `generated_tables.tex`. | `python3 paper/make_tables.py` |

### `lib/` (runtime)

| File | Description | Usage |
|---|---|---|
| `edg_pn.h`, `edg_pn.c` | Petri-net layer v2: place step (offer, release record), transition step (fire / release / request), task loops, token source, `edg_pn_mark()`, `edg_pn_auto_release()`. | Link with `edg.c`. |
| `edg.h`, `edg.c` | Unmodified EDG gate library (`edg_gate_step`, input, gate, actuator tasks). | |
| `FreeRTOSConfig.h` | FreeRTOS configuration of the Pico builds. | Used by `pico/`. |
| `pico_sdk_import.cmake`, `FreeRTOS_Kernel_import.cmake` | SDK and kernel import for CMake. | Used by `pico/CMakeLists.txt`. |
| `host_stubs/*.h` | FreeRTOS/Pico stubs so the pure cores compile on Linux. | Used by explorer and unit tests. |
| `LICENSE` | Licence of the gate library. | |
| `test/pn_unit.c`, `test/Makefile` | 183 unit checks of the cores and of `edg_pn_auto_release()`. | `make -C lib/test` |

### `sims/explorer/` (exhaustive interleaving search)

| File | Description | Usage |
|---|---|---|
| `pn_explore.c` | Breadth-first explorer of all task interleavings of the closed, untimed model; checks legality against a reference token game, anomalies, stalls, coverage. Designs: `offer`, `offer*` (v1 rule), `release`, `release*` (v2), `naive-preset`, `naive-eager`. | `make && ./pn_explore [-v] [--max=N] [--preload] [--tight-queues] <net> <design>` |
| `nets.h` | All 15 nets: 11 validation nets (incl. `sensor-choice`, `sensor-choice-2`, `efc-pair`) and the embedded examples (job shop ×2, level crossing, car park). | Edit to add nets. |
| `Makefile` | Builds the explorer; `make selftest` runs pack/unpack self-checks. | `make`, `make selftest` |
| `run_explore.sh` | Whole campaign: sections `validation embedded naive traces tight mutants`, limit 2,000,000 states, ~10–15 min. | `bash run_explore.sh [section...]` |
| `check_mutants.py` | Four deliberate faults in temporary copies of `edg_pn.c`; each must be detected. | `python3 check_mutants.py` |
| `ATPN08_park3levels.pnml` | IOPT-Tools model that inspired the parking scenario (not reduced from it). | Reference. |
| `results/validation.txt` | Table 3 data. | Read by `paper/make_tables.py`. |
| `results/embedded.txt` | Table 4 search data (initial messages preloaded). | Read by `paper/make_tables.py`. |
| `results/explore/<net>.txt` | Per-net outputs of the last run. | |
| `results/naive.txt` | Direct wiring, bounded, with the shortest illegal firing. | |
| `results/traces.txt` | Shortest counterexample and stall traces. | |
| `results/tight.txt` | One queue slot per place and per transition input. | |
| `results/mutants.txt` | Mutant detection. | |

### `sims/emulator/` (RP2040 emulator, rp2040js 1.4.2)

| File | Description | Usage |
|---|---|---|
| `run_emulator.sh` | Installs rp2040js, fetches the boot ROM, runs all 8 images, checks every trace. | `bash sims/emulator/run_emulator.sh [binaries-dir]` |
| `run_model.js` | Runs one closed model image, replays its UART firings against the reference net, counts releases/requests, reports dead marking vs stall. | `node run_model.js <model> <bin> bootrom.cjs 12` |
| `run_kitting.js`, `check_kitting.js`, `check_kitting.test.js` | Kitting-cell scenario with scripted switches, its checker and the checker's tests. | `node check_kitting.js results/emu_kitting_trace.txt` |
| `run_mixer.js` | Batch-mixer scenario with LED probes. | `node run_mixer.js <bin> bootrom.cjs 20` |
| `verify_traces.py` | Independent Python replay of the six model traces against `../explorer/nets.h` (no emulator needed). | `python3 sims/emulator/verify_traces.py` |
| `fetch_bootrom.py`, `THIRD_PARTY.md` | Downloads the RP2040 B1 boot ROM (not redistributed); provenance. | |
| `package.json`, `package-lock.json` | Pins rp2040js 1.4.2. | `npm ci` |
| `results/emu_<model>.txt`, `.trace.gz` | Summary and raw UART trace of jobshop, jobshop_rev, levelcrossing, parking, sensorchoice, sensorchoice_v1. | |
| `results/emu_kitting_trace.txt`, `emu_mixer_trace.txt` | Sample scenarios. | |
| `results/reference_and_trace_check.txt` | Output of `verify_traces.py`. | |

### `rtos/` (FreeRTOS POSIX host runs)

| File | Description | Usage |
|---|---|---|
| `pn_freertos.c` | Builds each net of `sims/explorer/nets.h` from the library tasks, perturbs the schedule, checks every firing. | `./pn_freertos <net> <firings> [seed] [offer\|release]` |
| `Makefile`, `posix/FreeRTOSConfig.h`, `posix/shim.h` | Build for the POSIX port. | `make FREERTOS_KERNEL_PATH=...` |
| `run_freertos.sh` | 15 nets × 2 rules × 3 seeds, with a target of 10,000 firings per run. | `bash rtos/run_freertos.sh` |
| `results/freertos.txt` | 90 runs, 752,930 firings. | |

### `pico/` (firmware)

| File | Description | Usage |
|---|---|---|
| `CMakeLists.txt` | Builds all targets from `../lib` for RP2040 (`EDG_TARGET=sim`) or RP2350 (`hw`). | `cmake -S pico -B build-sim -G Ninja -DEDG_TARGET=sim -DPICO_NO_PICOTOOL=1 && cmake --build build-sim` |
| `models/main.c` | Closed models: `jobshop`, `jobshop_rev`, `levelcrossing`, `parking`, `sensorchoice`, and `sensorchoice_v1` (built without release inputs). | |
| `samples/01-kitting-cell/` | Kitting cell with switches and LEDs (Fig. 5); `diagram.json`, `wokwi.toml` for Wokwi. | target `kitting` |
| `samples/02-batch-mixer/` | Batch mixer (Petri net + gates). | target `mixer` |
| `binaries/*.bin` | RP2040 images used for the emulator results. | Input of `sims/emulator`. |
| `build_logs/firmware-sim.txt`, `firmware-hw.txt` | Toolchain versions, sizes and SHA-256 of both builds (0 warnings). | |
