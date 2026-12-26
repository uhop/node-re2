// Does a counted repeat of a large class slow a validator such as a check of names?
// The number is the upper limit of the repeat, and the length of the text.
import {RE2} from '../re2.js';
import {CLASSES, makeWord} from './unicode-class-texts.mjs';

export const params = [5, 13, 14, 15, 16, 20, 30];

export default limit => {
  const bytes = Buffer.from(makeWord('Cyrillic', limit));
  const check = name => {
    const re = new RE2(
      '^[' + CLASSES.Cyrillic[name] + ']{3,' + limit + '}$',
      'u'
    );
    if (!re.test(bytes)) throw new Error(name + ' does not match');
    return n => {
      let count = 0;
      for (let i = 0; i < n; ++i) if (re.test(bytes)) ++count;
      return count;
    };
  };
  return {
    small: check('small'),
    native: check('native'),
    expanded: check('expanded')
  };
};
