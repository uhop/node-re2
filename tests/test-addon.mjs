import test from 'tape-six';
import vm from 'node:vm';
import {RE2} from '../re2.js';

// tests

test('test methods reject a wrong receiver', t => {
  const set = new RE2.Set(['a']);
  t.throws(() => RE2.prototype.exec.call({}, 'a'), TypeError);
  t.throws(() => RE2.prototype.exec.call(set, 'a'), TypeError);
  t.throws(() => RE2.prototype.test.call(Object.create(RE2.prototype), 'a'));
  t.throws(() => RE2.prototype.toString.call(1), TypeError);
  t.throws(() => RE2.Set.prototype.test.call(new RE2('a'), 'a'), TypeError);
});

test('test accessors answer for a wrong receiver', t => {
  const fake = Object.create(RE2.prototype);
  t.equal(fake.source, '(?:)');
  t.equal(fake.flags, '');
  t.equal(fake.global, undefined);
  t.equal(fake.lastIndex, undefined);
  t.throws(() => (fake.lastIndex = 1), TypeError);
  t.equal(RE2.Set.prototype.size, 0);
  t.deepEqual(RE2.Set.prototype.sources, []);
});

test('test constructors work without new and in a subclass', t => {
  class Sub extends RE2 {}
  const sub = new Sub('a+', 'g');
  t.ok(sub instanceof Sub);
  t.ok(sub instanceof RE2);
  t.equal(sub.exec('caaat')[0], 'aaa');
  t.ok(RE2('x') instanceof RE2);
  t.ok(RE2.Set(['x']) instanceof RE2.Set);
  t.equal(RE2.name, 'RE2');
});

test('test a RegExp of another realm', t => {
  const re = new RE2(vm.runInNewContext('/a\\/b/gi'));
  t.equal(re.source, 'a\\/b');
  t.equal(re.flags, 'giu');
  const set = new RE2.Set([vm.runInNewContext('/A/i')]);
  t.equal(set.flags, 'iu');
  t.ok(set.test('a'));
});

test('test a RegExp is recognized by its brand', t => {
  const tagged = /zz/g;
  tagged[Symbol.toStringTag] = 'X';
  t.equal(new RE2(tagged).toString(), '/zz/gu');
  t.equal(new RE2.Set([tagged]).source, 'zz');

  const fake = {[Symbol.toStringTag]: 'RegExp', source: 'q', flags: 'g'};
  t.throws(() => new RE2(fake), TypeError);
  t.throws(() => new RE2.Set([fake]), TypeError);
});

test('test a SharedArrayBuffer of another realm', t => {
  const buffer = vm.runInNewContext(
    'const s = new SharedArrayBuffer(3); new Uint8Array(s).set([97, 98, 99]); s'
  );
  t.ok(new RE2('abc').test(buffer));
  t.equal(new RE2('.+').exec(buffer)[0].toString(), 'abc');
  t.ok(new RE2.Set(['abc']).test(buffer));

  const fake = Object.create(SharedArrayBuffer.prototype);
  t.ok(new RE2('^\\[object').test(fake));
});

test('test a replacer that re-enters its RE2 object', t => {
  const re = new RE2('b', 'g');
  t.equal(
    re.replace('abcabc', () => re.replace('xbx', 'Y')),
    'axYxcaxYxc'
  );
  const unicode = new RE2('é', 'g');
  t.equal(
    unicode.replace('aébéc', () => (unicode.exec('zzézzé'), '_')),
    'a_b_c'
  );
});

test('test a lastIndex loop that changes its string', t => {
  const re = new RE2('\\p{L}+', 'g');
  const text = 'привет мир 😀 hello';
  const found = [];
  for (let match; (match = re.exec(text));) {
    found.push([match[0], match.index]);
  }
  t.deepEqual(found, [
    ['привет', 0],
    ['мир', 7],
    ['hello', 14]
  ]);

  t.equal(re.exec(text)[0], 'привет');
  t.equal(re.exec('aa bb cc dd ee ff')[0], 'cc');
  re.lastIndex = 0;
  t.equal(re.exec(text)[0], 'привет');
  t.equal(re.exec(text.slice(0, 5) + text.slice(5))[0], 'мир');
});

test('test a long string in a lastIndex loop', t => {
  const re = new RE2('é', 'g');
  const text = 'aé'.repeat(100000);
  let count = 0;
  while (re.exec(text)) ++count;
  t.equal(count, 100000);
  t.equal(re.lastIndex, 0);
});

test('test strings of a kept size that change between calls', t => {
  const re = new RE2('é(\\d)');
  const first = 'aé'.repeat(2000) + 'é1',
    second = 'bé'.repeat(2000) + 'é2';
  for (let i = 0; i < 3; ++i) {
    t.equal(re.exec(first).index, 4000);
    t.equal(re.exec(first)[1], '1');
    t.equal(re.exec(second)[1], '2');
    t.equal(re.search(second), 4000);
  }

  const sticky = new RE2('é', 'y');
  sticky.lastIndex = 1;
  t.ok(sticky.test(first));
  t.equal(sticky.lastIndex, 2);
  t.notOk(sticky.test(first));
  sticky.lastIndex = 3;
  t.ok(sticky.test(second));
  t.equal(sticky.lastIndex, 4);
});

test('test a replacer result with NUL characters', t => {
  t.equal(
    new RE2('\0').replace('a\0b', () => '\0\0'),
    'a\0\0b'
  );
});
