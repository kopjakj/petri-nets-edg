#!/usr/bin/env bash
# Run every firmware image on the rp2040js emulator and check the traces.
#   bash run_emulator.sh [binaries-dir]     (default: ../../pico/binaries)
# Needs Node.js 22, npm and Python 3. Installs the pinned rp2040js 1.4.2 into
# node_modules/ and downloads the RP2040 B1 boot ROM (not redistributed; see
# THIRD_PARTY.md). Writes results/. Exit status 1 if any check fails.
set -euo pipefail
cd "$(dirname "$0")"
BIN=$(realpath "${1:-../../pico/binaries}")
[ -d node_modules/rp2040js ] || npm ci --no-audit --no-fund
[ -f bootrom.cjs ] || python3 fetch_bootrom.py
mkdir -p results
rc=0
for m in jobshop jobshop_rev levelcrossing parking sensorchoice sensorchoice_v1; do
    TRACE_OUT="results/emu_$m.trace" node run_model.js "$m" "$BIN/$m.bin" bootrom.cjs 12 \
        > "results/emu_$m.txt" || rc=1
    gzip -9 -n -f "results/emu_$m.trace"
    echo "$m: $(grep -E '^firings' results/emu_$m.txt)"
done
node run_kitting.js "$BIN/kitting.bin" bootrom.cjs 12 > results/emu_kitting_trace.txt || rc=1
node check_kitting.js results/emu_kitting_trace.txt | tail -1 || rc=1
node --test check_kitting.test.js > /dev/null || rc=1
node run_mixer.js "$BIN/mixer.bin" bootrom.cjs 20 > results/emu_mixer_trace.txt || rc=1
grep -E '^(firings|LEDs as expected)' results/emu_mixer_trace.txt
python3 verify_traces.py | tee results/reference_and_trace_check.txt || rc=1
exit $rc
