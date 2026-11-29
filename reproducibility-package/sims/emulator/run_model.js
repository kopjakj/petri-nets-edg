/*==============================================================================
 *  run_model.js -- one embedded model on an emulated RP2040, with a replay
 *                  of the UART trace in the reference token game.
 *
 *  Models: jobshop | jobshop_rev | levelcrossing | parking | sensorchoice |
 *          sensorchoice_v1 (the same net built with the version-1 offer rule)
 *
 *  No stimulus: all nets are closed. The firmware prints one "fire" line per
 *  firing and drives one LED per monitored place. The checker
 *    * replays every firing against the reference marking (legality),
 *    * counts protocol anomalies and malformed lines (a malformed line means
 *      the trace cannot be replayed reliably, so it is reported, not skipped),
 *    * counts the release and request messages of version 2,
 *    * evaluates the model's predicate on the REFERENCE marking after every
 *      replayed firing (this is not a check of the local place counts that
 *      drive the LEDs),
 *    * counts the distinct reference markings the run visited,
 *    * reports no firing for STALL_S seconds as a dead marking (no transition
 *      enabled in the reference net) or as a STALL (some transition enabled),
 *    * compares the LED levels with the reference marking at the end.
 *
 *  usage: node run_model.js <model> <firmware.bin> <bootrom.js> [seconds]
 *  env:   STALL_S (default 3), TRACE_OUT=<file> to keep the raw trace
 *============================================================================*/
const fs = require('fs');
const path = require('path');
const { Simulator } = require('rp2040js');

const [,, model, binPath, romPath, secArg] = process.argv;
if (!model || !binPath || !romPath) {
  console.error('usage: node run_model.js <jobshop|jobshop_rev|levelcrossing|parking|sensorchoice|sensorchoice_v1> <firmware.bin> <bootrom.js> [seconds]');
  process.exit(2);
}
const { bootromB1 } = require(path.resolve(romPath));
const END_S = Number(secArg || 12);
const STALL_S = Number(process.env.STALL_S || 3);
const LED_PIN = [16, 17, 18, 19, 20, 21, 22, 26];

const JOBSHOP = {
  places: ['j1', 'j1m1', 'j1m2', 'j2', 'j2m1', 'j2m2', 'm1', 'm2'],
  m0: { j1: 1, j2: 1, m1: 1, m2: 1 },
  T: {
    j1_m1:    { pre: ['j1', 'm1'],   post: ['j1m1'] },
    j1_m1_m2: { pre: ['j1m1', 'm2'], post: ['j1m2', 'm1'] },
    j1_end:   { pre: ['j1m2'],       post: ['j1', 'm2'] },
    j2_m2:    { pre: ['j2', 'm2'],   post: ['j2m2'] },
    j2_m2_m1: { pre: ['j2m2', 'm1'], post: ['j2m1', 'm2'] },
    j2_end:   { pre: ['j2m1'],       post: ['j2', 'm1'] },
  },
};

const NETS = {
  jobshop: JOBSHOP,
  jobshop_rev: JOBSHOP,
  levelcrossing: {
    places: ['far', 'near', 'zone', 'evA', 'evB', 'okA', 'okB', 'gUp', 'gDown', 'mvDown', 'mvUp', 'go'],
    leds:   ['gUp', 'gDown', 'mvDown', 'mvUp', 'near', 'zone'],
    m0: { far: 1, okA: 1, okB: 1, gUp: 1 },
    T: {
      sense:   { pre: ['far', 'okA'],  post: ['near', 'evA'] },
      lower:   { pre: ['evA', 'gUp'],  post: ['mvDown', 'okA'] },
      lowered: { pre: ['mvDown'],      post: ['gDown', 'go'] },
      cross:   { pre: ['near', 'go'],  post: ['zone'] },
      passed:  { pre: ['zone', 'okB'], post: ['far', 'evB'] },
      raise:   { pre: ['evB', 'gDown'], post: ['mvUp', 'okB'] },
      raised:  { pre: ['mvUp'],        post: ['gUp'] },
    },
    predicate: { name: 'zone > 0 implies gDown > 0', ok: (M) => !(M.zone > 0) || M.gDown > 0 },
  },
  parking: {
    places: ['Out', 'FreeIn1', 'WaitingIn1', 'EnteringIn1', 'FreePlaces', 'InArea1', 'InArea2',
             'InSlop12', 'OnSlop12', 'InSlop21', 'OnSlop21', 'FreeOut1', 'WaitingOut1', 'EnteringOut1'],
    leds:   ['FreePlaces', 'WaitingIn1', 'InArea1', 'InArea2', 'OnSlop12', 'OnSlop21'],
    m0: { Out: 3, FreeIn1: 1, FreePlaces: 2, InSlop12: 1, InSlop21: 1, FreeOut1: 1 },
    T: {
      ArriveIn1:   { pre: ['Out', 'FreeIn1'],          post: ['WaitingIn1'] },
      LeaveIn1:    { pre: ['WaitingIn1'],              post: ['FreeIn1', 'Out'] },
      got_ticket1: { pre: ['WaitingIn1', 'FreePlaces'], post: ['EnteringIn1', 'InArea1'] },
      EnteredIn1:  { pre: ['EnteringIn1'],             post: ['FreeIn1'] },
      Enter12:     { pre: ['InArea1', 'InSlop12'],     post: ['OnSlop12'] },
      Exit12:      { pre: ['OnSlop12'],                post: ['InArea2', 'InSlop12'] },
      Enter21:     { pre: ['InArea2', 'InSlop21'],     post: ['OnSlop21'] },
      Exit21:      { pre: ['OnSlop21'],                post: ['InArea1', 'InSlop21'] },
      ArriveOut1:  { pre: ['FreeOut1'],                post: ['WaitingOut1'] },
      LeaveOut1:   { pre: ['WaitingOut1'],             post: ['FreeOut1'] },
      paid1:       { pre: ['WaitingOut1', 'InArea1'],  post: ['EnteringOut1', 'FreePlaces'] },
      EnteredOut1: { pre: ['EnteringOut1'],            post: ['FreeOut1', 'Out'] },
    },
    predicate: { name: 'FreePlaces + cars inside = 2',
                 ok: (M) => M.FreePlaces + M.InArea1 + M.InArea2 + M.OnSlop12 + M.OnSlop21 === 2 },
  },
};
NETS.sensorchoice = {
  places: ['part', 'idleA', 'idleB', 'okA', 'okB', 'doneA', 'doneB'],
  m0: { part: 1, idleB: 1 },
  T: {
    senseA: { pre: ['idleA'],        post: ['okA'] },
    senseB: { pre: ['idleB'],        post: ['okB'] },
    toA:    { pre: ['part', 'okA'],  post: ['doneA'] },
    toB:    { pre: ['part', 'okB'],  post: ['doneB'] },
    retA:   { pre: ['doneA'],        post: ['part', 'idleA'] },
    retB:   { pre: ['doneB'],        post: ['part', 'idleB'] },
  },
};
NETS.sensorchoice_v1 = NETS.sensorchoice;

const net = NETS[model];
if (!net) { console.error('unknown model ' + model); process.exit(2); }

/* --- run the firmware --------------------------------------------------------- */
const sim = new Simulator();
const clock = sim.clock;
const mcu = sim.rp2040;
mcu.logger = { debug() {}, info() {}, warn() {}, error() {} };
mcu.loadBootrom(bootromB1);
mcu.flash.set(fs.readFileSync(binPath), 0);
mcu.core.PC = 0x10000000;

let uart = '';
const lines = [];
mcu.uart[0].onByte = (b) => {
  if (b === 10) { lines.push({ t: clock.nanos / 1e9, s: uart.replace(/\r$/, '') }); uart = ''; }
  else uart += String.fromCharCode(b);
};

const cycleNanos = 1e9 / 125000000;
while (clock.nanos < END_S * 1e9) {
  if (mcu.core.waiting) {
    let d = clock.nanosToNextAlarm;
    if (!(d > 0) || !isFinite(d)) d = 1e6;
    clock.tick(d);
    if (mcu.core.interruptsUpdated && mcu.core.checkForInterrupts()) mcu.core.waiting = false;
  } else {
    clock.tick(mcu.core.executeInstruction() * cycleNanos);
  }
}
if (process.env.TRACE_OUT) {
  fs.writeFileSync(process.env.TRACE_OUT, lines.map((l) => l.t.toFixed(4) + '\t' + l.s).join('\n') + '\n');
}

/* --- replay ------------------------------------------------------------------- */
const M = {};
for (const p of net.places) M[p] = net.m0[p] || 0;
const key = () => net.places.map((p) => M[p]).join(',');
const visited = new Set([key()]);
let fires = 0, illegal = 0, anomalies = 0, malformed = 0, unsafe = 0, releases = 0, requests = 0;
let firstFire = 0, lastFire = 0, firstIllegal = -1, heap = null;
let Mprev = null;
const seq = [];
const BANNER = /^(?:|starting scheduler\.\.\.|tasks=\d+ heap_free=\d+|release inputs: (?:configured, \d+ transition\(s\) keep every offer|none \(version-1 offer rule\))|=== Event-Driven Gates :: cmp [\w -]+ ===|\(distance-descriptor software gates on RP2350 \+ FreeRTOS\))$/;
for (const { t, s } of lines) {
  const h = s.match(/^tasks=(\d+) heap_free=(\d+)$/);
  if (h) heap = { tasks: Number(h[1]), free: Number(h[2]) };
  if (s.includes('!!')) { anomalies++; continue; }
  const r = s.match(/^\[(\w+)\s*\] (release|request)$/);
  if (r && net.T[r[1]]) { if (r[2] === 'release') releases++; else requests++; continue; }
  const m = s.match(/^\[(\w+)\s*\] fire$/);
  if (!m || !net.T[m[1]]) {
    if (!BANNER.test(s)) malformed++;
    continue;
  }
  const tr = net.T[m[1]];
  fires++; seq.push(m[1]);
  if (!firstFire) firstFire = t;
  lastFire = t;
  if (!tr.pre.every((p) => M[p] > 0)) { if (firstIllegal < 0) firstIllegal = fires - 1; illegal++; }
  Mprev = { ...M };
  tr.pre.forEach((p) => M[p]--);
  tr.post.forEach((p) => M[p]++);
  visited.add(key());
  if (net.predicate && !net.predicate.ok(M)) unsafe++;
}

const led = (n) => (mcu.gpio[n].outputValue ? 1 : 0);
const ledPlaces = net.leds || net.places;
const matches = (mk) => ledPlaces.every((p, i) => led(LED_PIN[i]) === ((mk[p] || 0) > 0 ? 1 : 0));
const ledsWhich = matches(M) ? 'yes, the marking after the last firing'
  : (Mprev && matches(Mprev) ? 'yes, the marking before the last firing (deposit pending)' : 'NO (sampled inside a transfer)');
const quiet = (END_S - lastFire) >= STALL_S;
const dead = !Object.values(net.T).some((tr) => tr.pre.every((p) => M[p] > 0));

console.log(`model               : ${model}`);
console.log(`simulated time      : ${END_S} s, ${lines.length} trace lines, malformed lines: ${malformed}`);
if (heap) console.log(`tasks / free heap   : ${heap.tasks} / ${heap.free} bytes at scheduler start`);
console.log(`firings             : ${fires}, illegal: ${illegal}, anomalies: ${anomalies}`);
console.log(`releases / requests : ${releases} / ${requests}`);
if (firstIllegal >= 0) console.log(`first illegal       : firing #${firstIllegal} (${seq[firstIllegal]})`);
if (net.predicate) console.log(`reference predicate : ${net.predicate.name}: ${unsafe === 0 ? 'holds in every replayed reference marking' : 'VIOLATED ' + unsafe + ' times'}`);
console.log(`distinct markings   : ${visited.size}`);
console.log(`last firing at      : ${lastFire.toFixed(3)} s${quiet ? (dead ? '  (dead marking: no transition enabled)' : '  (STALL: no firing for >= ' + STALL_S + ' s, a transition is enabled)') : ''}`);
console.log(`firing sequence     : ${seq.slice(0, 30).join(' ')}${seq.length > 30 ? ' ...' : ''}`);
console.log(`final marking (ref) : ${JSON.stringify(M)}`);
console.log(`LEDs                : ${LED_PIN.slice(0, ledPlaces.length).map(led).join('')}  (${ledPlaces.join(' ')})`);
console.log(`LEDs match marking  : ${ledsWhich}`);
if (fires > 1) console.log(`mean interval       : ${(1e6 * (lastFire - firstFire) / (fires - 1)).toFixed(1)} us per firing`);
process.exit(illegal || anomalies || malformed || unsafe ? 1 : 0);
