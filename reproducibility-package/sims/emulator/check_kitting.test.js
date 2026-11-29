// The prefix is a legal token-game trace and has consistent final LEDs.
// It must still fail the complete, four-part scenario.
const assert = require('node:assert/strict');
const { readFileSync } = require('node:fs');
const { join } = require('node:path');
const { test } = require('node:test');
const { checkKitting } = require('./check_kitting');

const trace = readFileSync(join(__dirname, 'results/emu_kitting_trace.txt'), 'utf8');
const lines = trace.split('\n').flatMap(row => {
  const match = row.match(/^\s*(\d+\.\d+)\s+(.*)$/);
  return match ? [{ t: Number(match[1]), s: match[2] }] : [];
});
const leds = { IN: 0, QA: 0, QB: 0, DONE: 1 };

test('accepts the recorded complete scenario', () => checkKitting(lines, leds));
test('rejects a legal prefix with self-consistent LEDs', () => {
  assert.throws(() => checkKitting(lines.filter(line => line.t < 2), { ...leds, DONE: 0 }),
    /missing source event/);
});
test('rejects a source event outside its scripted pulse', () => {
  const late = lines.map(line => line.s.includes('arrive') && line.t === 1 ? { ...line, t: 1.8 } : line);
  assert.throws(() => checkKitting(late, leds), /unexpected source event/);
});
test('rejects a missing shipment', () => {
  const missing = lines.filter(line => !/^\[ship\s*\] fire$/.test(line.s));
  assert.throws(() => checkKitting(missing, leds), /kits shipped/);
});
test('rejects a missing final place update despite correct LEDs', () => {
  const missing = lines.filter(line => !(line.s.startsWith('[RB') && line.s.includes('-1') && line.t > 8));
  assert.throws(() => checkKitting(missing, leds), /final reported place counts/);
});
test('rejects an incorrect GPIO endpoint', () => {
  assert.throws(() => checkKitting(lines, { ...leds, QA: 1 }), /final LEDs/);
});
