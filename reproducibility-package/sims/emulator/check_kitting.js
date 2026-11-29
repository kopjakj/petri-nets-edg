// Replay the kitting scenario from UART events and the four final GPIO levels.
// The input pulses and the expected production totals are independent of the firmware.
const assert = require('node:assert/strict');
const fs = require('node:fs');

const pulses = [
  { on: 1, off: 1.5, input: 'PART', source: 'arrive' },
  { on: 2, off: 2.5, input: 'PART', source: 'arrive' },
  { on: 3, off: 3.5, input: 'PART', source: 'arrive' },
  { on: 6, off: 6.5, input: 'SHIP', source: 'order' },
  { on: 7, off: 7.5, input: 'PART', source: 'arrive' },
];
const net = {
  toA:   { pre: ['IN'], post: ['QA'] },
  toB:   { pre: ['IN'], post: ['QB'] },
  workA: { pre: ['QA'], post: ['RA'] },
  workB: { pre: ['QB'], post: ['RB'] },
  join:  { pre: ['RA', 'RB'], post: ['DONE'] },
  ship:  { pre: ['DONE', 'TAKE'], post: [] },
};
const initial = { IN: 0, QA: 0, QB: 0, RA: 0, RB: 0, DONE: 0, TAKE: 0 };
const expected = { ...initial, DONE: 1 };

function checkKitting(lines, leds) {
  const marking = { ...initial };
  const local = {};
  const sequence = [];
  const dispatch = [];
  let sourceCount = 0;
  const banner = /^(?:|=== Event-Driven Gates :: (?:01|13) Petri net: kitting cell ===|\(distance-descriptor software gates on RP2350 \+ FreeRTOS\)|starting scheduler\.\.\.)$/;
  const input = /^\[(?:PART|SHIP)\s*\] in =[01] \((?:init|chg)\)$/;
  for (const { t, s } of lines) {
    assert.ok(!s.includes('!!'), s);
    if (banner.test(s) || input.test(s)) continue;
    const event = s.match(/^\[(\w+)\s*\] (.*)$/);
    assert.ok(event, `malformed UART line: ${s}`);
    const [, name, action] = event;
    if (action === 'token') {
      const pulse = pulses[sourceCount++];
      assert.ok(pulse && pulse.source === name && pulse.on <= t && t < pulse.off,
        `unexpected source event ${name} at ${t} s (pulse ${sourceCount})`);
      marking[name === 'arrive' ? 'IN' : 'TAKE']++;
    } else if (action === 'fire') {
      const transition = net[name];
      assert.ok(transition && transition.pre.every(p => marking[p] > 0), `illegal firing: ${name}`);
      for (const p of transition.pre) marking[p]--;
      for (const p of transition.post) marking[p]++;
      sequence.push(name);
      if (name === 'toA' || name === 'toB') dispatch.push(name);
    } else if (Object.hasOwn(initial, name)) {
      const report = action.match(/^(init|\+1|-1)\s+M=(\d+)$/);
      assert.ok(report, `invalid place report: ${s}`);
      const count = Number(report[2]);
      if (report[1] === 'init') {
        assert.ok(!Object.hasOwn(local, name) && count === 0, s);
      } else {
        assert.equal(count, local[name] + Number(report[1]), s);
      }
      local[name] = count;
    } else {
      assert.fail(`unrecognized UART event: ${s}`);
    }
  }
  assert.equal(sourceCount, pulses.length, 'missing source event');
  assert.deepEqual(dispatch, ['toA', 'toB', 'toA', 'toB'], 'lane rotation');
  assert.equal(sequence.filter(n => n === 'join').length, 2, 'kits assembled');
  assert.equal(sequence.filter(n => n === 'ship').length, 1, 'kits shipped');
  assert.equal(sequence.length, 11, 'internal firings');
  assert.deepEqual(marking, expected, 'final reference marking');
  assert.deepEqual(local, expected, 'final reported place counts');
  assert.deepEqual(leds, { IN: 0, QA: 0, QB: 0, DONE: 1 }, 'final LEDs');
  console.log('firing sequence     : ' + sequence.join(' '));
  console.log('scenario verified   : 4 parts, 1 request, 2 kits assembled, 1 shipped');
  console.log('final marking (ref) : ' + JSON.stringify(marking));
}

module.exports = { pulses, checkKitting };

if (require.main === module) {
  const trace = fs.readFileSync(process.argv[2], 'utf8');
  const lines = [];
  for (const row of trace.split(/\r?\n/)) {
    if (/^\s*--- check -+\s*$/.test(row)) break;
    if (!row.trim()) continue;
    const match = row.match(/^\s*(\d+\.\d+)\s+(.*)$/);
    assert.ok(match, `malformed timestamped UART row: ${row}`);
    lines.push({ t: Number(match[1]), s: match[2] });
  }
  const pins = trace.match(/^final LEDs\s*:\s*IN=([01]) QA=([01]) QB=([01]) DONE=([01])\s*$/m);
  assert.ok(pins, 'missing endpoint GPIO sample');
  checkKitting(lines, { IN: +pins[1], QA: +pins[2], QB: +pins[3], DONE: +pins[4] });
}
