import test from 'tape-six';
import {RE2} from '../re2.js';

const COUNT = 2000;

const nextTick = () => new Promise(resolve => setImmediate(resolve));

const countCollected = async make => {
  let collected = 0;
  const registry = new FinalizationRegistry(() => ++collected);
  for (let i = 0; i < COUNT; ++i) {
    registry.register(make(i));
    if (i % 100 === 99) await nextTick();
  }
  await nextTick();
  return collected;
};

// tests

test('test dropped objects that scanned a long text are collected', async t => {
  const text = Buffer.alloc(100_000, 'b');
  const collected = await countCollected(i => {
    const re = new RE2('a' + i, 'u');
    re.test(text);
    return re;
  });
  t.ok(collected > COUNT / 2);
});

test('test dropped objects with a large compiled pattern are collected', async t => {
  const collected = await countCollected(() => new RE2('^\\p{L}+$', 'u'));
  t.ok(collected > COUNT / 2);
});

test('test dropped sets that scanned a long text are collected', async t => {
  const text = Buffer.alloc(100_000, 'b');
  const collected = await countCollected(i => {
    const set = new RE2.Set(['a' + i, 'c'], 'u');
    set.test(text);
    return set;
  });
  t.ok(collected > COUNT / 2);
});

test('test dropped sets of many patterns are collected', async t => {
  const filler = 'filler'.repeat(40);
  const patterns = Array.from({length: 20}, (_, i) => 'a' + i + filler);
  const collected = await countCollected(() => new RE2.Set(patterns, 'u'));
  t.ok(collected > COUNT / 2);
});
