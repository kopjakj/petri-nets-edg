# Implementation and validation changelog

This changelog compares the original plain offer rule with the
release-and-request implementation and records changes to the validation tools.
Every fix below was re-tested; the evidence column names the result file.

## A. Runtime (lib/edg_pn.c, lib/edg_pn.h)

| # | Error | Effect | Fix | Evidence |
|---|---|---|---|---|
| A1 | **Parked token.** A place offered its token to the next consumer in round-robin order even if that transition's other inputs were empty, and kept the offer until the transition fired. | A choice steered by condition places (part → toA needs okA, part → toB needs okB) stops when okA never arrives although toB is enabled. Mutual exclusion with an idle client stops the same way. | **Release and request.** Each transition may have one *release input* (its only shared input, chosen by `edg_pn_auto_release()` from the wiring). Offers from it arrive as `(true, init)`; the transition uses such an offer at once if all its other (kept) offers are present, otherwise gives it back at once with `(false, init)`. The place then offers the token to the next consumer that has not released it; after all have released it stops. A transition whose kept offers become complete sends `(true, init)` (request), which clears the record and restarts the offers. | `sims/explorer/results/validation.txt`: mutex-idle and sensor-choice stall under `offer`/`offer*`, 0 stalls under `release`/`release*`. `rtos/results/freertos.txt`: 6 stalled runs, all with the old rule. `sims/emulator/results/emu_sensorchoice_v1.txt` (stall after 1 firing) vs `emu_sensorchoice.txt` (70 firings, 71 releases, 23 requests). |
| A2 | **Release counted, not recorded** (in the first version of the fix). The place stopped after *n* consecutive releases. | With a non-round-robin choice the same consumer could release twice in a row; the place went quiet without offering the ready consumer (explorer: 1 stall in sensor-choice, design `release*`). | The place keeps a **bitmask of consumers that released**; it offers only to consumers not in the mask and stops only when every bit is set. The proof no longer depends on round robin. | `lib/test/pn_unit.c` (test "a consumer that released is skipped"); `results/validation.txt`, sensor-choice `release*`: 0 stalls. |
| A3 | Initial tokens were sent as `(true, init)`, so both initialization kinds were in use after start-up. | No free message kinds for release and request. | `edg_pn_mark()` posts one `(false, init)` initialization, then one deposit `(true, chg)` per token. The first `(false, init)` a place processes is its initialization; later ones are releases. | unit tests; all searches start this way. |
| A4 | Anomaly messages did not say which message caused them. | Harder diagnosis. | The place reports the interpreted kind (deposit, withdrawal, release ...). | `lib/edg_pn.c` |

Unchanged on purpose: free-choice nets behave exactly as before (their
consumers have no kept inputs, so they never release); round-robin order still
restricts which legal choices happen (kitting: 5 of 9 markings).

## B. Simulations and checkers

| # | Error | Fix |
|---|---|---|
| B1 | Several copies of the library (`petri/`, `samples/common`, the old upstream copy) could drift apart. | One library in `lib/`, used by the explorer, the FreeRTOS harness and all firmware. |
| B2 | The explorer had one design per rule and a separate net header for each group of nets. | One net file (`sims/explorer/nets.h`, 15 nets); designs `offer`, `offer*`, `release`, `release*`, `naive-preset`, `naive-eager`; per-place initialization order as in the firmware. |
| B3 | Fault injection had two mutants. | Four mutants, including two for the new protocol (fire before the kept offers are complete; never send a request). All are detected (`results/mutants.txt`). |
| B4 | Searches of up to 60 million states took hours. | Limit 2,000,000 states; capped searches are marked INCOMPLETE and their coverage is a lower bound. Embedded examples are searched with the initial messages preloaded, as the firmware starts. |
| B5 | `check_kitting.js` accepted only the old banner number "13". | Accepts "01" (current sample number) and "13". |
| B6 | `run_kitting.js` no longer printed the `--- check ---` separator, so its output could not be re-checked by `check_kitting.js`. | Separator restored; `check_kitting.test.js` reads the new result path. |
| B7 | `run_model.js` checked the parking capacity as `<= 2`, the paper states `= 2`; it called the reference-marking predicate "safety". | Checks `FreePlaces + cars inside = 2`, reports it as a *reference predicate*, and distinguishes a dead marking from a stall. |
| B8 | `verify_traces.py` could not parse the merged net file (regular expression stopped at the first `} }`). | Exact pattern for arc lists, consistency check of list lengths, release/request lines accepted. |
| B9 | `run_freertos.sh` printed "runs: 0" (counter incremented in a pipeline subshell). | Counts the result files. |
| B10 | The batch-buffer firmware trace had merged `printf` lines and failed replay. | Model removed; it was not used in the paper. |

## C. Manuscript and tables

| # | Error | Fix |
|---|---|---|
| C1 | Proposition 2 covered only free-choice nets; the paper described the stall but offered no remedy. | New Section 3.4 (release and request, new Figure 4); Proposition 2 now covers all nets with *single shared inputs*, with a proof that uses only per-sender FIFO order. |
| C2 | Figure 2 omitted the output deposits, the `level false` broadcast and the withdrawals of the illegal second firing; Figure 3 sent the re-offer too late. | Redrawn from the code and the explorer trace. |
| C3 | The job shop "avoided" its dead marking only because of the consumer order of m2 (offer rule). | Reported correctly: the dead marking belongs to the net; with release and request it is reached in both consumer orders (explorer, FreeRTOS, emulator). |
| C4 | Queue bound `k_p + 2` did not include protocol messages. | `k_p + 2 c_p + 2`, with `c_p` the consumers whose release input is p. |
| C5 | All result numbers, tables and the abstract referred to the old campaign. | Regenerated from the new results (`paper/make_tables.py`). |

## D. Does the implementation behave exactly like the Petri net? No.

The implementation behaves like a **subset** of the Petri net, not like the
net itself. In formal terms: every run of the implementation is a run of the
net (trace inclusion), but not every run of the net is a run of the
implementation, and the two are not equivalent (for example, not bisimilar).

**What matches**

* Every firing sequence the implementation produces is a legal firing
  sequence of the net (Proposition 1). It never does something the net could
  not do.
* If the implementation stops (quiescence), the net is dead as well, provided
  every transition has at most one shared input place (Proposition 2).

**What does not match**

| # | Difference | Example / evidence |
|---|---|---|
| D1 | **Not all behaviour of the net is produced.** Round robin decides each choice by turn, not freely. | `kitting`: round robin reaches 5 of 9 reference markings and never enters the two dead markings (`sims/explorer/results/validation.txt`). With arbitrary choice all markings were reached in the small test nets, but this is not proven in general. |
| D2 | **No fairness or liveness guarantee.** A transition can be starved while others keep firing; a partial deadlock can exist while the rest of the net keeps running. | Proposition 2 concerns global quiescence only. |
| D3 | **Transitions with two or more shared inputs can still stall** under the supplied anonymous implementation, which keeps every offer. | `philosophers-2`, `efc-pair` (stalls under arbitrary choice), the parking transition `paid1`. The manuscript describes a separate indexed grouped protocol. |
| D4 | **The marking is not observable atomically.** While a token moves, local place counts differ from the reference marking, so outputs (LEDs, actuators) can show states the net never has. | Level crossing: locally `zone = 1` while `gDown = 0`; parking: local capacity sum 3 instead of 2 (paper, Section 6). |
| D5 | **Timing.** `vTaskDelay` makes the task ready after the specified ticks; scheduling may delay its resumption further. The Petri net has no notion of time. | Kitting trace: firing at 1.000 s, deposit at 1.902 s (0.902 s elapsed in the emulator run). |

The paper claims only the legality result and the no-premature-stop result for
nets with single shared inputs, which is consistent with this list.

## E. Remaining limitations (not errors, stated in the paper)

* Transitions with **two or more shared inputs** (dining philosophers,
  `efc-pair`, the parking transition `paid1`) cannot tell which shared place
  offered; they keep every offer and can still stall. The separate indexed
  grouped protocol grants complete input sets and proves firing legality only.
* Round robin decides choices by turn; it restricts reachable behaviour.
* Local place counts (LEDs, actuators) can briefly disagree with the marking.
* Capped searches (2,000,000 states) are incomplete; physical-board timing,
  stack peaks and energy were not measured; the firmware was built with Arm GCC
  16.2 and Pico SDK 2.1.1 (the earlier campaign used GCC 13.2 and SDK 2.3.x).
