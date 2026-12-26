// RE2 or RegExp for a large class? Both scan the same string of 10,000 characters.
// RE2 converts the string once and keeps the copy, so this is the scan alone.
import {RE2} from '../re2.js';
import {CLASSES, makeText} from './unicode-class-texts.mjs';

export const params = Object.keys(CLASSES);

export default kind => {
  const text = makeText(kind, 10_000);
  const scan = Engine => {
    const re = new Engine('^[' + CLASSES[kind].native + ' ]+$', 'u');
    if (!re.test(text)) throw new Error('no match');
    return n => {
      let count = 0;
      for (let i = 0; i < n; ++i) if (re.test(text)) ++count;
      return count;
    };
  };
  return {RE2: scan(RE2), RegExp: scan(RegExp)};
};
