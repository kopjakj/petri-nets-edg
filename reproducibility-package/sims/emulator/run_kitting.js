/*==============================================================================
 *  run_kitting.js  --  sample 01 (the kitting-cell Petri net) on an EMULATED
 *                      RP2040, with scripted switch flips and a trace check.
 *
 *  Loads the unmodified RP2040 firmware image of ../../../samples/01-
 *  kitting-cell into rp2040js (the instruction-level RP2040 emulator that the
 *  Wokwi simulator is built on), flips the PART and SHIP switches at scripted
 *  simulated times, records the UART trace, and then replays the trace in a
 *  reference token game: every "fire" line must be a legal firing.
 *
 *  usage:  node run_kitting.js <firmware.bin> <bootrom.js> [seconds]
 *     firmware.bin : arm-none-eabi-objcopy -O binary edg01_kitting_cell.elf firmware.bin
 *     bootrom.js   : the RP2040 B1 boot ROM as a CommonJS module exporting
 *                    `bootromB1` (see README.md for how to obtain it)
 *============================================================================*/
const fs = require('fs');
const { pulses, checkKitting } = require('./check_kitting');
const { Simulator } = require('rp2040js');

const [,, binPath, romPath, secArg] = process.argv;
if (!binPath || !romPath) { console.error('usage: node run_kitting.js <firmware.bin> <bootrom.js> [seconds]'); process.exit(2); }
const { bootromB1 } = require(require('path').resolve(romPath));
const END_S = Number(secArg || 12);

const sim = new Simulator();                 /* used only as a container: we step it ourselves */
const clock = sim.clock;
const mcu = sim.rp2040;
mcu.logger = { debug() {}, info() {}, warn() {}, error() {} };   /* silence emulator chatter */
mcu.loadBootrom(bootromB1);
mcu.flash.set(fs.readFileSync(binPath), 0);
mcu.core.PC = 0x10000000;

const PIN = { PART: 14, SHIP: 15, IN: 16, QA: 17, QB: 18, DONE: 19 };
mcu.gpio[PIN.PART].setInputValue(true);      /* switches rest high (pull-up, active low) */
mcu.gpio[PIN.SHIP].setInputValue(true);

/* scripted stimulus: [simulated seconds, pin, level]  (low = switch on) */
const script = pulses.flatMap(({ on, off, input }) =>
  [[on, PIN[input], false], [off, PIN[input], true]]);

let uart = '';
const lines = [];
mcu.uart[0].onByte = (b) => {
  if (b === 10) { lines.push({ t: clock.nanos / 1e9, s: uart.replace(/\r$/, '') }); uart = ''; }
  else uart += String.fromCharCode(b);
};

const cycleNanos = 1e9 / 125000000;
let next = 0;
while (clock.nanos < END_S * 1e9) {
  while (next < script.length && clock.nanos >= script[next][0] * 1e9) {
    mcu.gpio[script[next][1]].setInputValue(script[next][2]); next++;
  }
  if (mcu.core.waiting) {
    /* the core sleeps (tickless idle): jump to the next timer alarm, but never past the next stimulus */
    let d = clock.nanosToNextAlarm;
    if (next < script.length) d = Math.min(d, Math.max(1, script[next][0] * 1e9 - clock.nanos));
    if (!(d > 0) || !isFinite(d)) d = 1e6;
    clock.tick(d);
    /* On the hardware a SysTick exception ends WFI. The emulator's stock run loop only
     * notices it when an instruction is executed, which a sleeping core never does, so
     * the check is made here. */
    if (mcu.core.interruptsUpdated && mcu.core.checkForInterrupts()) mcu.core.waiting = false;
  } else {
    clock.tick(mcu.core.executeInstruction() * cycleNanos);
  }
}

/* --- print the trace ------------------------------------------------------- */
for (const l of lines) console.log(`${l.t.toFixed(3).padStart(8)}  ${l.s}`);

const leds = {};
for (const name of ['IN', 'QA', 'QB', 'DONE']) {
  leds[name] = Number(Boolean(mcu.gpio[PIN[name]].outputValue));
}
console.log('\n--- check -------------------------------------------------------');
console.log(`simulated time      : ${END_S} s, ${lines.length} trace lines`);
console.log(`final LEDs          : IN=${leds.IN} QA=${leds.QA} QB=${leds.QB} DONE=${leds.DONE}`);
checkKitting(lines, leds);
