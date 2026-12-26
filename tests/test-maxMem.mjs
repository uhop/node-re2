import test from 'tape-six';
import {RE2} from '../re2.js';

const MIB = 1024 * 1024;

// too large for the default budget
const LARGE = '\\p{L}{500}';

// tests

test('maxMem raises the limit of a pattern', t => {
  t.throws(() => new RE2(LARGE, 'u'));

  const re = new RE2(LARGE, 'u', {maxMem: 64 * MIB});
  t.ok(re.test('я'.repeat(500)));
  t.notOk(re.test('я'.repeat(499)));
});

test('maxMem lowers the limit of a pattern', t => {
  t.ok(new RE2('\\p{L}{100}', 'u'));
  t.throws(() => new RE2('\\p{L}{100}', 'u', {maxMem: MIB}));
});

test('maxMem stays with the copies', t => {
  const re = new RE2(LARGE, 'gu', {maxMem: 64 * MIB});
  const text = 'я'.repeat(1000);

  t.equal([...text.matchAll(re)].length, 2);
  t.equal(new RE2(re).flags, 'gu');
  t.equal(text.match(new RE2(re, 'giu')).length, 2);
  t.ok(new RE2(re, 'su', {}).test(text));
  t.throws(() => new RE2(re, 'gu', {maxMem: 8 * MIB}));
});

test('maxMem works without flags and without new', t => {
  const options = {maxMem: 16 * MIB};

  t.equal(new RE2(/a/gi, undefined, options).flags, 'giu');
  t.equal(new RE2(new RE2('a', 'gi'), undefined, options).flags, 'giu');
  t.equal(new RE2('a', undefined, options).flags, 'u');
  t.equal(RE2('a', 'i', options).flags, 'iu');
});

test('maxMem results are the same as in RegExp', t => {
  const word = 'приветWORLDéß中文';
  const texts = [2, 5, 15, 16, 30, 70, 100, 101, 130].flatMap(length => {
    const letters = word.repeat(10).slice(0, length);
    return [letters, '12 ' + letters + '! ' + letters + ' 3'];
  });
  for (const source of ['^\\p{L}{3,30}$', '(\\p{L}{3,30})(!)?']) {
    const re2 = new RE2(source, 'gu', {maxMem: 64 * MIB});
    const re = new RegExp(source, 'gu');
    const matches = re => texts.map(text => [...text.matchAll(re)]);
    t.deepEqual(matches(re2), matches(re), source);
  }
});

test('maxMem rejects invalid values', t => {
  for (const maxMem of [0, -1, 1.5, NaN, Infinity, 2 ** 53, '1024', {}, true]) {
    try {
      new RE2('a', 'u', {maxMem});
      t.fail(String(maxMem));
    } catch (error) {
      t.ok(error instanceof TypeError, String(maxMem));
    }
  }
  for (const options of [undefined, null, {}, {maxMem: undefined}])
    t.ok(new RE2('a', 'u', options).test('a'));
});

test('undefined flags keep the flags of the pattern', t => {
  t.equal(new RE2(/a/gi, undefined).flags, 'giu');
  t.equal(new RE2(new RE2('a', 'gimsy'), undefined).flags, 'gimsuy');
  t.equal(new RE2('a', undefined).flags, 'u');
  t.equal(new RE2(/a/gi, '').flags, 'u');
});
