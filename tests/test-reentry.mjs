import {spawnSync} from 'node:child_process';
import {setFlagsFromString} from 'node:v8';
import {runInNewContext} from 'node:vm';
import test from 'tape-six';
import {RE2} from '../re2.js';

setFlagsFromString('--expose-gc');
const gc = runInNewContext('gc');

const SIZE = 100_000;

const bytes = options => {
  const buffer = new ArrayBuffer(SIZE, options);
  new Uint8Array(buffer).fill(0x61);
  return buffer;
};

const release = buffer => {
  buffer.transfer(0);
  gc();
  return Buffer.alloc(SIZE, 0x53);
};

// tests

test('test a replacer that reuses its RE2 object on another string', t => {
  const run = Engine => {
    const re = new Engine('a', 'gu');
    const text = 'a'.repeat(SIZE) + 'é';
    text.replace(re, '');
    const kept = [];
    return text.replace(re, () => {
      if (kept.length < 8) {
        'other'.replace(re, '');
        gc();
        kept.push(Buffer.alloc(SIZE + 2, 0x53));
      }
      return 'b';
    });
  };
  t.ok(run(RE2) === run(RegExp));
});

test('test a replacer that reuses its RE2 object on the same string', t => {
  const run = Engine => {
    const re = new Engine('a', 'gu');
    const text = 'a'.repeat(SIZE) + 'é';
    text.replace(re, '');
    const kept = [];
    return text.replace(re, () => {
      if (kept.length < 8) {
        text.search(re);
        gc();
        kept.push(Buffer.alloc(SIZE + 2, 0x53));
      }
      return 'b';
    });
  };
  t.ok(run(RE2) === run(RegExp));
});

test('test a nested replace keeps the type of its subject', t => {
  const re = new RE2('a', 'u');
  t.equal(
    'aa'.replace(re, () => (re.test(Buffer.from('bbbb')), 'b')),
    'ba'
  );
  const result = re.replace(Buffer.from('aa'), () => (re.test('bbbb'), 'b'));
  t.ok(Buffer.isBuffer(result));
  t.equal(result.toString(), 'ba');
});

test('test a replacer that detaches or resizes its subject', t => {
  const re = new RE2('a', 'gu');
  const expected = Buffer.alloc(SIZE, 0x62);

  const detached = bytes();
  let kept;
  t.ok(
    re
      .replace(detached, () => ((kept ||= release(detached)), 'b'))
      .equals(expected)
  );

  const resized = bytes({maxByteLength: SIZE});
  t.ok(re.replace(resized, () => (resized.resize(0), 'b')).equals(expected));
});

test('test a replacement is converted before the subject is read', t => {
  const re = new RE2('a', 'gu');

  const forObject = bytes({maxByteLength: SIZE});
  const replacement = {toString: () => (forObject.resize(2), 'b')};
  t.equal(re.replace(forObject, replacement).toString(), 'bb');

  const forFlag = bytes({maxByteLength: SIZE});
  const replacer = () => 'b';
  Object.defineProperty(replacer, 'useBuffers', {
    get: () => (forFlag.resize(2), true)
  });
  t.equal(re.replace(forFlag, replacer).toString(), 'bb');
});

test('test conversions run in the order of RegExp', t => {
  const run = Engine => {
    const order = [];
    const subject = {toString: () => (order.push('subject'), 'a')};
    const replacement = {toString: () => (order.push('replacement'), 'b')};
    const re = new Engine('a', 'u');
    order.push(re[Symbol.replace](subject, replacement));
    re[Symbol.replace](subject, (...args) => (order.push(args.at(-1)), 'b'));
    return order;
  };
  t.deepEqual(run(RE2), run(RegExp));
});

test('test an exception from useBuffers reaches the caller', t => {
  const replacer = () => 'b';
  Object.defineProperty(replacer, 'useBuffers', {
    get() {
      throw new RangeError('useBuffers');
    }
  });
  t.throws(() => new RE2('a', 'u').replace('a', replacer), RangeError);
});

test('test a replacer result keeps its NUL characters', t => {
  t.equal(
    'a-b'.replace(new RE2('-', 'u'), () => '\0+\0'),
    'a\0+\0b'
  );
});

test('test results ignore setters of Array.prototype', t => {
  const names = ['0', '1', 'index', 'input', 'groups', 'indices'];
  let calls = 0;
  const set = () => ++calls;
  const collect = () => {
    const subject = () => Buffer.from('ab');
    return [
      new RE2('(?<x>a)(b)', 'du').exec(subject()),
      new RE2('(?<x>a)(b)', 'du').exec('ab'),
      new RE2('(?<x>a)(b)', 'du').match('ab'),
      new RE2('(a)(b)', 'du').match(subject()),
      new RE2('.', 'gu').match(subject()),
      new RE2('', 'u').split(subject()),
      new RE2('', 'u').split('ab'),
      new RE2('x', 'u').split(''),
      new RE2.Set(['a', 'b'], 'u').match('ab'),
      new RE2.Set(['a', 'b'], 'u').sources
    ];
  };
  const expected = collect();
  let actual;
  for (const name of names) {
    Object.defineProperty(Array.prototype, name, {configurable: true, set});
  }
  try {
    actual = collect();
  } finally {
    for (const name of names) {
      delete Array.prototype[name];
    }
  }
  t.equal(calls, 0);
  t.deepEqual(actual, expected);
});

// a child process, because the warning level is global to the process
const warningProbe = async path => {
  const {RE2} = (await import(path)).default;
  const pattern = new ArrayBuffer(100_000);
  new Uint8Array(pattern).fill(0x61);
  let kept;
  console.error = () => {
    pattern.transfer(0);
    globalThis.gc();
    kept = Buffer.alloc(100_000, 0x53);
  };
  RE2.unicodeWarningLevel = 'warn';
  const re = new RE2(new Uint8Array(pattern, 0, 1000));
  const found = [1000, 999].map(size => re.test('a'.repeat(size)));
  console.log(JSON.stringify([kept.length, ...found]));
};

test('test a warning handler that detaches a binary pattern', t => {
  const path = JSON.stringify(new URL('../re2.js', import.meta.url).href);
  const child = spawnSync(
    process.execPath,
    ['--expose-gc', '-e', `(${warningProbe})(${path})`],
    {encoding: 'utf8'}
  );
  t.equal(child.status, 0);
  t.equal(child.stdout.trim(), '[100000,true,false]');
});
