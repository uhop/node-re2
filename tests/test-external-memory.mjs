import test from 'tape-six';
import {RE2} from '../re2.js';

const COUNT = 2000;

const nextTick = () => new Promise(resolve => setImmediate(resolve));

const countCollected = async use => {
  let collected = 0;
  const registry = new FinalizationRegistry(() => ++collected);
  for (let i = 0; i < COUNT; ++i) {
    const re = new RE2('a' + i, 'u');
    use(re);
    registry.register(re);
    if (i % 100 === 99) await nextTick();
  }
  await nextTick();
  return collected;
};

// tests

test('test dropped objects that scanned a long text are collected', async t => {
  const text = Buffer.alloc(100_000, 'b');
  t.ok((await countCollected(re => re.test(text))) > COUNT / 2);
});
