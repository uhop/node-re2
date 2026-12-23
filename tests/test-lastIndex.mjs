import test from 'tape-six';
import {RE2} from '../re2.js';

const operations = {
  exec: (re, str) => re.exec(str),
  test: (re, str) => re.test(str),
  match: (re, str) => str.match(re),
  search: (re, str) => str.search(re),
  split: (re, str) => str.split(re),
  'replace with a template': (re, str) => str.replace(re, '<$&>'),
  'replace with a function': (re, str) =>
    str.replace(re, (...args) => '<' + args.at(-2) + '>')
};

const outcome = (re, operation, str, lastIndex) => {
  re.lastIndex = lastIndex;
  const result = operation(re, str);
  return {
    result: Array.isArray(result) ? [...result] : result,
    index: result?.index,
    lastIndex: re.lastIndex
  };
};

for (const [name, operation] of Object.entries(operations)) {
  test('test lastIndex like RegExp: ' + name, t => {
    for (const flags of ['u', 'gu', 'uy', 'guy']) {
      for (const pattern of ['a', '(b)|x', 'none', 'c?']) {
        for (const str of ['abca', 'éaбb', 'a'.repeat(1500)]) {
          for (const lastIndex of [0, 1, 2, 4, 9, 2000]) {
            t.deepEqual(
              outcome(new RE2(pattern, flags), operation, str, lastIndex),
              outcome(new RegExp(pattern, flags), operation, str, lastIndex),
              [pattern, flags, str.length, lastIndex].join(' ')
            );
          }
        }
      }
    }
  });
}
