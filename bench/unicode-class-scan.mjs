// Does the size of a character class change the time RE2 takes to scan a text?
// Every variant accepts the same 10,000 characters and differs only in the class.
import {RE2} from '../re2.js';
import {CLASSES, makeText} from './unicode-class-texts.mjs';

export const params = Object.keys(CLASSES);

export default kind => {
  const bytes = Buffer.from(makeText(kind, 10_000));
  const scan = name => {
    const re = new RE2('^[' + CLASSES[kind][name] + ' ]+$', 'u');
    if (!re.test(bytes)) throw new Error(name + ' does not match');
    return n => {
      let count = 0;
      for (let i = 0; i < n; ++i) if (re.test(bytes)) ++count;
      return count;
    };
  };
  return {
    small: scan('small'),
    native: scan('native'),
    expanded: scan('expanded')
  };
};
