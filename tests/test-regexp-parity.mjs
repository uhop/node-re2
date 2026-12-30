import test from 'tape-six';
import * as fc from 'fast-check';
import 'tape-six-fast-check';
import {inspect, isDeepStrictEqual} from 'node:util';
import {RE2} from '../re2.js';

// The same cases each time, or as many new ones as asked for. To replay
// a failure, use the seed and the path from its report.
const newRuns = Number(process.env.RE2_PARITY_RUNS);
const params = newRuns ? {numRuns: newRuns} : {numRuns: 2000, seed: 1};

// U+017F and U+212A stay out: with the i flag, \b differs next to them.
const CHARS = [
  ...'abABz19_ -/]$\0\t\n\v\r\u{a0}\u{2028}\u{301}éÉжЖσςΣⱥȺ中😀𐐀𐐨'
];

// RE2 reads the first group itself; node-re2 expands the second one
const RE2_PROPERTIES = ['L', 'Lu', 'Lowercase_Letter', 'Script=Greek'];
const PROPERTIES = [...RE2_PROPERTIES, 'scx=Latn', 'Uppercase', 'Emoji'];

const FEATURES = [
  'dot',
  'class',
  'escape',
  'property',
  'anchor',
  'boundary',
  'choice',
  'capture',
  'loop'
];

// patterns

const char = fc.record({
  kind: fc.constant('char'),
  index: fc.nat(99),
  form: fc.constantFrom('plain', 'code', 'units', 'control')
});
const escape = fc.record({
  kind: fc.constant('escape'),
  name: fc.constantFrom(...'dDwWsS')
});
const property = fc.record({
  kind: fc.constant('property'),
  name: fc.constantFrom(...PROPERTIES),
  negated: fc.boolean()
});
const range = fc.record({
  kind: fc.constant('range'),
  from: fc.nat(99),
  to: fc.nat(99)
});

const {node} = fc.letrec(tie => ({
  node: fc.oneof(
    {depthSize: 'small', withCrossShrink: true},
    {arbitrary: char, weight: 4},
    fc.record({kind: fc.constant('dot')}),
    escape,
    property,
    fc.record({
      kind: fc.constant('class'),
      negated: fc.boolean(),
      items: fc.array(fc.oneof(char, range, escape, property), {
        minLength: 1,
        maxLength: 3
      })
    }),
    fc.record({
      kind: fc.constant('anchor'),
      name: fc.constantFrom('^', '$')
    }),
    fc.record({
      kind: fc.constant('boundary'),
      name: fc.constantFrom('\\b', '\\B')
    }),
    {
      arbitrary: fc.record({
        kind: fc.constant('sequence'),
        items: fc.array(tie('node'), {maxLength: 4})
      }),
      weight: 3
    },
    fc.record({
      kind: fc.constant('choice'),
      items: fc.array(tie('node'), {minLength: 2, maxLength: 3})
    }),
    fc.record({
      kind: fc.constant('capture'),
      named: fc.boolean(),
      body: tie('node')
    }),
    {
      arbitrary: fc.record({
        kind: fc.constant('loop'),
        count: fc.constantFrom('*', '+', '?', '{2}', '{1,2}', '{2,}'),
        lazy: fc.boolean(),
        body: tie('node')
      }),
      weight: 2
    }
  )
}));

const quote = text => text.replace(/[\\^$.*+?()[\]{}|/]/g, '\\$&');

const renderChar = (text, form) => {
  const code = text.codePointAt(0);
  if (form === 'code') return '\\u{' + code.toString(16) + '}';
  if (form === 'units')
    return text
      .split('')
      .map(unit => '\\u' + unit.charCodeAt(0).toString(16).padStart(4, '0'))
      .join('');
  if (form === 'control' && code > 0 && code < 27)
    return '\\c' + String.fromCharCode(96 + code);
  return quote(text);
};

const LINE_START = '^(?<![\\r\\u{2028}\\u{2029}])'; // code-rules: allow lookbehind
const LINE_END = '$(?![\\r\\u{2028}\\u{2029}])';

// V8 matches \B between the halves of a surrogate pair, and on Node 26
// /[^a]$/u doesn't match an astral character: these forms avoid both.
const NOT_BOUNDARY = '\\B(?=[^]|$)';
const TEXT_END = '(?=$)';

// What RE2's syntax means, spelled for RegExp: see "Edge cases" in the wiki.
const SPACE = '\\t\\n\\f\\r ';
const NOT_SPACE = '\\0-\\x08\\x0b\\x0e-\\x1f!-\\u{10ffff}';

const render = (root, {chars, features, flags}, isRegExp) => {
  let groups = 0;

  const pick = index => chars[index % chars.length];

  const renderEscape = (name, inClass) => {
    if (!isRegExp || (name !== 's' && name !== 'S')) return '\\' + name;
    const set = name === 's' ? SPACE : NOT_SPACE;
    return inClass ? set : '[' + set + ']';
  };

  const renderProperty = ({name, negated}, inClass) => {
    if (!negated) return '\\p{' + name + '}';
    if (flags.includes('i') && RE2_PROPERTIES.includes(name)) {
      if (inClass) return '\\p{' + name + '}';
      if (isRegExp) return '[^\\p{' + name + '}]';
    }
    return '\\P{' + name + '}';
  };

  const renderItem = item => {
    if (item.kind === 'escape') return renderEscape(item.name, true);
    if (item.kind === 'property') return renderProperty(item, true);
    if (item.kind === 'range') {
      const [from, to] = [pick(item.from), pick(item.to)].sort(
        (a, b) => a.codePointAt(0) - b.codePointAt(0)
      );
      return renderChar(from, 'code') + '-' + renderChar(to, 'code');
    }
    const text = pick(item.index);
    return text === '-' ? '\\-' : renderChar(text, item.form);
  };

  const atom = source => ({source, isAtom: true, isNullable: false});
  const assertion = source => ({source, isAtom: false, isNullable: true});
  const empty = {source: '', isAtom: false, isNullable: true};

  const visit = (node, inLoop) => {
    const {kind} = node;
    if (kind === 'char') return atom(renderChar(pick(node.index), node.form));
    if (kind === 'sequence') {
      const items = node.items.map(item => visit(item, inLoop));
      return {
        source: items.map(item => item.source).join(''),
        isAtom: false,
        isNullable: items.every(item => item.isNullable)
      };
    }
    if (!features.includes(kind))
      return node.body ? visit(node.body, inLoop) : empty;
    switch (kind) {
      case 'dot':
        return atom(isRegExp && !flags.includes('s') ? '[^\\n]' : '.');
      case 'escape':
        return atom(renderEscape(node.name, false));
      case 'property':
        return atom(renderProperty(node, false));
      case 'class':
        return atom(
          (node.negated ? '[^' : '[') +
            node.items.map(renderItem).join('') +
            ']'
        );
      case 'anchor':
        if (!isRegExp) return assertion(node.name);
        if (node.name === '^')
          return assertion(flags.includes('m') ? LINE_START : '^');
        return assertion(flags.includes('m') ? LINE_END : TEXT_END);
      case 'boundary':
        return assertion(
          isRegExp && node.name === '\\B' ? NOT_BOUNDARY : node.name
        );
      case 'choice': {
        const items = node.items.map(item => visit(item, inLoop));
        return {
          source: '(?:' + items.map(item => item.source).join('|') + ')',
          isAtom: true,
          isNullable: items.some(item => item.isNullable)
        };
      }
      case 'capture': {
        // RegExp clears the groups of a loop at each iteration
        const open = inLoop
          ? '(?:'
          : node.named
            ? '(?<g' + ++groups + '>'
            : '(';
        const body = visit(node.body, inLoop);
        return {...body, source: open + body.source + ')', isAtom: true};
      }
      case 'loop': {
        const body = visit(node.body, inLoop || node.count !== '?');
        // the engines disagree on empty iterations
        if (body.isNullable) return body;
        return {
          source:
            (body.isAtom ? body.source : '(?:' + body.source + ')') +
            node.count +
            (node.lazy ? '?' : ''),
          isAtom: false,
          isNullable: node.count === '*' || node.count === '?'
        };
      }
    }
  };

  return visit(root, false).source;
};

const flagSet = fc.subarray([...'dgimsy']).map(flags => flags.join('') + 'u');

// a character set and features of its own for each case: swarm testing
const pattern = fc
  .record({
    root: node,
    chars: fc.subarray(CHARS, {minLength: 1, maxLength: 6}),
    features: fc.subarray(FEATURES),
    flags: flagSet
  })
  .map(({root, ...options}) => ({
    source: render(root, options, false),
    regExpSource: render(root, options, true),
    flags: options.flags,
    chars: options.chars
  }));

// calls

const TEMPLATES = ['', '-', '$$', '$&', '$1', '$2x', '$01', '$<g1>', "$`|$'"];

const offsetsByExec = (re, text, {groups, limit = Infinity}) => {
  const copy = new RegExp(re.source, re.flags.replace('d', '') + 'd');
  copy.lastIndex = re.lastIndex;
  const result = [];
  let nextIndex = 0;
  for (let count = 0; count < limit; ++count) {
    const match = copy.exec(text);
    if (!match) break;
    for (let i = 0; i <= groups; ++i)
      result.push(...(match.indices[i] || [-1, -1]));
    if (!match[0] && re.global)
      copy.lastIndex += text.codePointAt(copy.lastIndex) > 0xffff ? 2 : 1;
    nextIndex = copy.lastIndex;
    if (!re.global) break;
  }
  if (re.global || re.sticky)
    re.lastIndex = re.global && limit === Infinity ? 0 : nextIndex;
  return Int32Array.from(result);
};

const OPERATIONS = {
  exec: (re, text) => re.exec(text),
  test: (re, text) => re.test(text),
  match: (re, text) => text.match(re),
  matchAll: (re, text) => re.global && [...text.matchAll(re)],
  search: (re, text) => text.search(re),
  split: (re, text, {limit}) => text.split(re, limit),
  replace: (re, text, {template}) => text.replace(re, template),
  replaceByFunction: (re, text) => {
    const calls = [];
    const result = text.replace(re, (...args) => '<' + calls.push(args) + '>');
    return {result, calls};
  },
  offsets: (re, text, {groups, limit}) => {
    const options = {groups, limit: limit || undefined};
    return re.offsets
      ? re.offsets(text, options)
      : offsetsByExec(re, text, options);
  }
};

const usesLastIndex = ({global, sticky}, name) =>
  (global || sticky) && !['matchAll', 'search', 'split'].includes(name);

const call = fc.record({
  name: fc.constantFrom(...Object.keys(OPERATIONS)),
  text: fc.array(fc.nat(99), {maxLength: 10}),
  lastIndex: fc.option(fc.nat(12), {nil: undefined}),
  options: fc.record({
    template: fc.constantFrom(...TEMPLATES),
    limit: fc.option(fc.nat(3), {nil: undefined}),
    groups: fc.nat(2)
  })
});

const run = (re, {name, text, lastIndex, options}, chars) => {
  const input = text.map(index => chars[index % chars.length]).join('');
  if (lastIndex !== undefined) re.lastIndex = lastIndex;
  const start = re.lastIndex;
  const isMoved = re instanceof RegExp && input.codePointAt(start - 1) > 0xffff;
  // inside a surrogate pair, RE2 starts from the next character, RegExp from this one
  if (isMoved) ++re.lastIndex;
  const result = OPERATIONS[name](re, input, options);
  if (isMoved && !usesLastIndex(re, name)) re.lastIndex = start;
  return {name, input, result, lastIndex: re.lastIndex};
};

test('generated patterns: the same results as RegExp', async t => {
  await t.prop(
    [pattern, fc.array(call, {minLength: 1, maxLength: 3})],
    ({source, regExpSource, flags, chars}, calls) => {
      const re2 = new RE2(source, flags);
      const re = new RegExp(regExpSource, flags);
      for (const item of calls) {
        const actual = run(re2, item, chars);
        const expected = run(re, item, chars);
        if (!isDeepStrictEqual(actual, expected))
          throw new Error(
            inspect({source, regExpSource, flags, actual, expected}, {depth: 6})
          );
      }
    },
    params
  );
});

test('generated patterns: a copy matches as a new object', async t => {
  await t.prop(
    [pattern, flagSet, fc.array(call, {minLength: 1, maxLength: 3})],
    ({source, flags, chars}, copyFlags, calls) => {
      const original = new RE2(source, flags);
      const pairs = [
        [original, new RE2(source, flags)],
        [new RE2(original), new RE2(source, flags)],
        [new RE2(original, copyFlags), new RE2(source, copyFlags)]
      ];
      for (const item of calls) {
        for (const [re, expectedRe] of pairs) {
          const actual = run(re, item, chars);
          const expected = run(expectedRe, item, chars);
          if (!isDeepStrictEqual(actual, expected))
            throw new Error(
              inspect({source, flags, copyFlags, actual, expected}, {depth: 6})
            );
        }
      }
    },
    params
  );
});

// pattern strings

const PARTS = [
  ...'\\\\\\/[]^-()?:<>{},|*+.$abJ01uxpPLné\n\0',
  '😀',
  '\\u{61}',
  '\\x61',
  '\\cJ',
  '\\cj',
  '\\b',
  '[]',
  '[^]',
  '\\p{L}',
  '\\P{Emoji}',
  '(?<a>'
];

const compile = (...args) => {
  try {
    return new RE2(...args);
  } catch {
    return null;
  }
};

test('generated pattern strings: source makes the same pattern', async t => {
  await t.prop(
    [fc.array(fc.constantFrom(...PARTS), {maxLength: 8})],
    parts => {
      const source = parts.join('');
      const re = compile(source, 'u');
      fc.pre(re);
      for (const copy of [
        new RE2(re.source, 'u'),
        new RE2(re),
        new RE2(Buffer.from(source), 'u')
      ]) {
        if (
          copy.source !== re.source ||
          copy.internalSource !== re.internalSource
        )
          return false;
      }
    },
    params
  );
});
