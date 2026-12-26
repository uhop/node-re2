import test from 'tape-six';
import {RE2} from '../re2.js';
import {Buffer} from 'node:buffer';

// utilities

const indices = (text, flags = 'g') =>
  [...text.matchAll(new RE2('\\B', flags))].map(match => match.index);

// tests

test('test \\B with no position between characters', t => {
  const text = 'b中c';

  t.equal(new RE2('\\B').test(text), false);
  t.equal(new RE2('\\B').search(text), -1);
  t.equal(new RE2('\\B').exec(text), null);
  t.equal(new RE2('\\B').match(text), null);
  t.equal(new RE2('\\B', 'g').match(text), null);
  t.deepEqual(indices(text), []);
  t.equal(new RE2('\\B', 'g').replace(text, '-'), text);
  t.equal(
    new RE2('\\B', 'g').replace(text, () => '-'),
    text
  );
  t.deepEqual(new RE2('\\B').split(text), [text]);

  const global = new RE2('\\B', 'g');
  t.equal(global.test(text), false);
  t.equal(global.lastIndex, 0);
});

test('test \\B between two multi-byte characters', t => {
  const text = 'a中中b';

  t.equal(new RE2('\\B').test(text), true);
  t.equal(new RE2('\\B').search(text), 2);
  t.equal(new RE2('\\B').exec(text).index, 2);
  t.equal(new RE2('\\B').match(text).index, 2);
  t.deepEqual([...new RE2('\\B', 'g').match(text)], ['']);
  t.deepEqual(indices(text), [2]);
  t.equal(new RE2('\\B', 'g').replace(text, '-'), 'a中-中b');
  t.equal(
    new RE2('\\B', 'g').replace(text, () => '-'),
    'a中-中b'
  );
  t.deepEqual(new RE2('\\B').split(text), ['a中', '中b']);

  const global = new RE2('\\B', 'g');
  t.equal(global.test(text), true);
  t.equal(global.lastIndex, 2);
});

// V8 evaluates \B on code units here and reports 2: the specification steps by code point
test('test \\B between two characters outside the BMP', t => {
  const text = 'a😀😀b';

  t.equal(new RE2('\\B').search(text), 3);
  t.equal(new RE2('\\B').exec(text).index, 3);
  t.deepEqual(indices(text), [3]);
  t.equal(new RE2('\\B', 'g').replace(text, '-'), 'a😀-😀b');
  t.deepEqual(new RE2('\\B').split(text), ['a😀', '😀b']);
});

test('test \\B at the ends of a multi-byte subject', t => {
  t.equal(new RE2('\\B').search('é'), 0);
  t.deepEqual(indices('é'), [0, 1]);
  t.equal(new RE2('\\B', 'g').replace('é', '-'), '-é-');
});

test('test \\B in a binary subject', t => {
  const none = Buffer.from('b中c'),
    one = Buffer.from('a中中b');

  t.equal(new RE2('\\B').test(none), false);
  t.equal(new RE2('\\B').search(none), -1);
  t.equal(new RE2('\\B').exec(none), null);
  t.equal(new RE2('\\B', 'g').match(none), null);
  t.ok(new RE2('\\B', 'g').replace(none, '-').equals(none));

  t.equal(new RE2('\\B').test(one), true);
  t.equal(new RE2('\\B').search(one), 4);
  t.equal(new RE2('\\B').exec(one).index, 4);
  t.equal(new RE2('\\B', 'g').match(one).length, 1);
  t.equal(new RE2('\\B', 'g').replace(one, '-').toString(), 'a中-中b');
});

test('test \\B combined with other terms', t => {
  const match = new RE2('\\B.').exec('a中中b');
  t.equal(match.index, 2);
  t.equal(match[0], '中');

  const alternative = new RE2('\\Bz|中').exec('a中');
  t.equal(alternative.index, 1);
  t.equal(alternative[0], '中');

  t.equal(new RE2('a\\B').test('a中'), false);
});

test('test \\B with a literal backslash in the pattern', t => {
  t.equal(new RE2('\\\\B').test('a\\Bc'), true);
  t.equal(new RE2('\\\\B').search('中\\B'), 1);
});

test('test sticky \\B keeps its position', t => {
  const re = new RE2('\\B', 'y');

  re.lastIndex = 2;
  t.equal(re.test('a中中b'), true);
  t.equal(re.lastIndex, 2);

  re.lastIndex = 1;
  t.equal(re.test('a中中b'), false);
  t.equal(re.lastIndex, 0);

  re.lastIndex = 2;
  t.equal(re.exec('a中中b').index, 2);
});

test('test \\b never lands inside a character', t => {
  t.deepEqual(
    [...'a中 b'.matchAll(new RE2('\\b', 'g'))].map(match => match.index),
    [...'a中 b'.matchAll(/\b/gu)].map(match => match.index)
  );
  t.equal(new RE2('\\b').test('中中'), false);
});

test('test \\B beside a long search takes linear time', t => {
  // the time of a quadratic search is minutes
  const count = 50_000;
  const pattern = 'a.*z|\\B';
  const re = new RE2(pattern);
  const start = performance.now();

  for (const unit of ['aé', 'a中', 'a😀']) {
    const text = unit.repeat(count) + 'a';
    t.equal(re.test(text), false);
    t.equal(re.exec(text), null);
    t.equal(text.search(re), -1);
    t.equal(text.match(re), null);
    t.equal(re.test(Buffer.from(text)), false);
    t.equal(text.search(new RE2(pattern)), -1);
    t.equal((text + '-').search(re), text.length + 1);
  }

  t.ok(performance.now() - start < 20_000);
});

test('test \\B with groups after a position inside a character', t => {
  const re = new RE2('(?<far>a.*z)|(\\B)(x?)', 'd');
  const result = re.exec('a中-中-');

  t.equal(result.index, 2);
  t.deepEqual([...result], ['', undefined, '', '']);
  t.equal(result.groups.far, undefined);
  t.deepEqual(result.indices[2], [2, 2]);
  t.deepEqual(
    [...'é--é'.matchAll(new RE2('a.*z|\\B', 'g'))].map(match => match.index),
    [0, 1, 2, 3, 4]
  );
});

test('test \\B in bytes that are not UTF-8', t => {
  const re = new RE2('a.*z|\\B');
  const search = (...bytes) => re.search(Buffer.from(bytes));

  t.equal(search(0x61, 0xe4, 0xb8, 0xad, 0x61, 0xff, 0x61), -1);
  t.equal(search(0x61, 0xe4, 0xb8, 0xad, 0x61, 0xff, 0x2d, 0x61), 6);
  t.equal(search(0x61, 0xe4, 0xb8, 0xad, 0x61, 0xe4, 0xb8, 0x61), -1);
  t.equal(search(0x61, 0xe4, 0xb8, 0xad, 0x61, 0x80, 0x80, 0x2d), 7);
  t.equal(search(0x61, 0xe4, 0xb8, 0xad, 0x80, 0x2d), 5);
  t.equal(search(0x61, 0xe4, 0xb8, 0xad, 0x62, 0xff, 0x61, 0x62, 0x7a), 6);
});
