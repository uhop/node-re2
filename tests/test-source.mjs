import test from 'tape-six';
import {RE2} from '../re2.js';

// tests

test('test source identity', t => {
  let re = new RE2('a\\cM\\u34\\u1234\\u10abcdz');
  t.equal(re.source, 'a\\cM\\u34\\u1234\\u10abcdz');

  re = new RE2('a\\cM\\u34\\u1234\\u{10abcd}z');
  t.equal(re.source, 'a\\cM\\u34\\u1234\\u{10abcd}z');

  re = new RE2('');
  t.equal(re.source, '(?:)');

  re = new RE2('foo/bar');
  t.equal(re.source, 'foo\\/bar');

  re = new RE2('foo\\/bar');
  t.equal(re.source, 'foo\\/bar');

  re = new RE2('(?<foo>bar)', 'u');
  t.equal(re.source, '(?<foo>bar)');
});

test('test source translation', t => {
  let re = new RE2('a\\cM\\u34\\u1234\\u10abcdz');
  t.equal(re.internalSource, 'a\\x0D\\x{34}\\x{1234}\\x{10ab}cdz');

  re = new RE2('a\\cM\\u34\\u1234\\u{10abcd}z');
  t.equal(re.internalSource, 'a\\x0D\\x{34}\\x{1234}\\x{10abcd}z');

  re = new RE2('');
  t.equal(re.internalSource, '(?:)');

  re = new RE2('foo/bar');
  t.equal(re.internalSource, 'foo\\/bar');

  re = new RE2('foo\\/bar');
  t.equal(re.internalSource, 'foo\\/bar');

  re = new RE2('(?<foo>bar)', 'u');
  t.equal(re.internalSource, '(?P<foo>bar)');

  re = new RE2('foo\\/bar', 'm');
  t.equal(re.internalSource, '(?m)foo\\/bar');

  re = new RE2('\\cM\\cm\\cZ\\cz');
  t.equal(re.internalSource, '\\x0D\\x0D\\x1A\\x1A');
});

test('test source: escaped surrogate pairs', t => {
  const compare = (source, internalSource) =>
    t.equal(new RE2(source, 'u').internalSource, internalSource);

  compare('\\ud83d\\ude00', '\\x{1F600}');
  compare('\\uD800\\uDC00\\uDBFF\\uDFFF', '\\x{10000}\\x{10FFFF}');
  compare('[\\ud83d\\ude00-\\ud83d\\ude02]', '[\\x{1F600}-\\x{1F602}]');

  // no pair
  compare('\\ud83d', '\\x{d83d}');
  compare('\\ud83da', '\\x{d83d}a');
  compare('\\ud83d\\u0061', '\\x{d83d}\\x{0061}');
  compare('\\ude00\\ud83d', '\\x{de00}\\x{d83d}');
  compare('\\ud83d\\u{de00}', '\\x{d83d}\\x{de00}');
  compare('\\ud83d\\ude0', '\\x{d83d}\\x{de0}');
  compare('\\\\ud83d\\ude00', '\\\\ud83d\\x{de00}');

  t.deepEqual('x😀'.match(new RE2('\\ud83d\\ude00', 'gu')), ['😀']);
  t.ok(new RE2.Set(['\\ud83d\\ude00'], 'u').test('x😀'));
});

test('test source: \\b in a character class', t => {
  const re = new RE2('[\\b]');
  t.equal(re.source, '[\\b]');
  t.equal(re.internalSource, '[\\x08]');
  t.equal(re.exec('a\b')?.index, 1);
  t.notOk(re.test('b'));

  t.equal('a\b\t b'.replace(new RE2(/[\b\t]+/g), '-'), 'a- b');
  t.equal('\b\nx'.replace(new RE2(/[^\b-\n]/), '-'), '\b\n-');

  // outside of a class it is still a word boundary
  t.equal('ab c'.replace(new RE2(/[a-c]\b/g), '-'), 'a- -');
  t.equal(new RE2('\\[\\b').internalSource, '\\[\\b');
});

test('test source: empty character classes', t => {
  const any = new RE2('[^]');
  t.equal(any.source, '[^]');
  t.equal(any.internalSource, '[\\x{0}-\\x{10FFFF}]');
  t.equal('a\n😀'.replace(new RE2(/[^]/g), '-'), '---');
  t.equal(new RE2(/<[^]*>/).exec('x<a\nb>')?.[0], '<a\nb>');

  const none = new RE2('[]');
  t.equal(none.source, '[]');
  t.notOk(none.test('a'));
  t.notOk(none.test(''));
  t.equal(new RE2(/[]|b/).exec('ab')?.index, 1);

  // the ] after it is a literal
  t.notOk(new RE2('[]a]').test(']a]'));
  t.equal(new RE2('[^]a]').exec('a]ba]')?.[0], 'ba]');

  // an escaped ] doesn't end the class
  t.equal(new RE2(/[\]a]+/).exec('x]a')?.[0], ']a');
  t.equal(new RE2(/[^\]a]/).exec(']ab')?.index, 2);

  t.ok(new RE2.Set(['x[^]y']).test('x\ny'));
});

test('test source backslashes', t => {
  const compare = (source, expected) => {
    const s = new RE2(source).source;
    t.equal(s, expected);
  };

  compare('a/b', 'a\\/b');
  compare('a\/b', 'a\\/b');
  compare('a\\/b', 'a\\/b');
  compare('a\\\/b', 'a\\/b');
  compare('a\\\\/b', 'a\\\\\\/b');
  compare('a\\\\\/b', 'a\\\\\\/b');

  compare('/a/b', '\\/a\\/b');
  compare('\\/a/b', '\\/a\\/b');
  compare('\\/a\\/b', '\\/a\\/b');
  compare('\\/a\\\\/b', '\\/a\\\\\\/b');
});
