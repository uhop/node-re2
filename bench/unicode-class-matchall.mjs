// Does a large class slow matchAll(), which copies the object on each call?
import {RE2} from '../re2.js';
import {CLASSES} from './unicode-class-texts.mjs';

const text = 'one two three four';

const words = name => {
  const re = new RE2('[' + CLASSES.ASCII[name] + ']+', 'gu');
  return n => {
    let count = 0;
    for (let i = 0; i < n; ++i)
      for (const match of text.matchAll(re)) count += match.index;
    return count;
  };
};

export default {
  small: words('small'),
  native: words('native'),
  expanded: words('expanded')
};
