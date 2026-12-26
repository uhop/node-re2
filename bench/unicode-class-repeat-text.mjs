// How does the slow counted repeat grow with the text?
// The number is the length of a text that has no match, so it is read to its end.
import {RE2} from '../re2.js';
import {CLASSES, makeText} from './unicode-class-texts.mjs';

export const params = [100, 1000, 10_000];

export default length => {
  const bytes = Buffer.from(makeText('Cyrillic', length));
  const search = name => {
    const re = new RE2('[' + CLASSES.Cyrillic[name] + ' ]{3,20}!', 'u');
    return n => {
      let count = 0;
      for (let i = 0; i < n; ++i) if (!re.test(bytes)) ++count;
      return count;
    };
  };
  return {small: search('small'), native: search('native')};
};
