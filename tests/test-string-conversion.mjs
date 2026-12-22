import test from 'tape-six';
import {RE2} from '../re2.js';

// the addon converts short strings anew and caches the others: 64 and 1024 are its limits
const SIZES = [0, 1, 63, 64, 65, 1023, 1024, 1025];

const LONE_SURROGATE = String.fromCharCode(0xd800);
const REPLACEMENT = String.fromCharCode(0xfffd);

const collect = (Engine, text) => {
  const sticky = new Engine('.', 'suy');
  const global = new Engine('b', 'gu');
  const found = [];
  for (let i = 0; i < 3; ++i) found.push(sticky.exec(text)?.[0]);
  sticky.lastIndex = Math.max(text.length - 1, 0);
  found.push(sticky.test(text), sticky.lastIndex);
  sticky.lastIndex = text.length + 1;
  found.push(sticky.test(text), sticky.lastIndex);
  return [
    ...found,
    text.search(global),
    text.match(global)?.length,
    text.split(global),
    text.replace(global, '<$&>'),
    text.replace(global, (match, offset) => match + offset)
  ];
};

// tests

test('test strings around the limits of the conversion', t => {
  for (const size of SIZES) {
    for (const unit of ['ab', 'éb', '中b']) {
      const text = unit.repeat(size).slice(0, size);
      t.deepEqual(collect(RE2, text), collect(RegExp, text));
    }
    const text = '😀b'.repeat(size);
    t.deepEqual(collect(RE2, text), collect(RegExp, text));
  }
});

test('test a lone surrogate reads as the replacement character', t => {
  for (const size of SIZES) {
    const text = 'a'.repeat(size) + LONE_SURROGATE + 'b';
    t.ok(new RE2('^a*' + REPLACEMENT + 'b$', 'u').test(text));
    t.ok(new RE2.Set([REPLACEMENT + 'b'], 'u').test(text));
    t.equal(
      '-b'.replace(new RE2('-', 'u'), text),
      'a'.repeat(size) + REPLACEMENT + 'bb'
    );
  }
});

test('test a short string leaves a scan of a long one alone', t => {
  const run = Engine => {
    const re = new Engine('é(b+)', 'gu');
    const text = 'ébbé'.repeat(1000);
    const found = [];
    for (let match; (match = re.exec(text));) {
      const {lastIndex} = re;
      re.lastIndex = 0;
      found.push(match.index, re.test('ébé'), re.lastIndex);
      re.lastIndex = lastIndex;
    }
    return found;
  };
  t.deepEqual(run(RE2), run(RegExp));
});

test('test a replacer that reuses its RE2 object on short strings', t => {
  const run = Engine => {
    const re = new Engine('(a)(é?)', 'gu');
    return ['a-aé-a', 'a-a-a'.repeat(50)].map(text =>
      text.replace(re, (match, first, second, offset) => {
        'z'.repeat(60).search(re);
        return first + second + offset;
      })
    );
  };
  t.deepEqual(run(RE2), run(RegExp));
});

test('test an object subject is converted on every call', t => {
  const run = Engine => {
    const re = new Engine('b', 'u');
    let text = 'a'.repeat(2000);
    const subject = {toString: () => text};
    const before = re.test(subject);
    text = 'b'.repeat(2000);
    return [before, re.test(subject)];
  };
  t.deepEqual(run(RE2), run(RegExp));
});

test('test a subject whose conversion reuses the RE2 object', t => {
  const run = Engine => {
    const re = new Engine('b', 'gu');
    const text = 'ab'.repeat(1000);
    const subject = {toString: () => ((re.lastIndex = 0), re.test('b'), text)};
    return [re.test(subject), re.lastIndex, re.exec(subject)?.index];
  };
  t.deepEqual(run(RE2), run(RegExp));
});
