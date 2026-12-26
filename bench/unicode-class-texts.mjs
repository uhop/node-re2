// Words of 2 to 10 characters joined by spaces, the same on every run.
const mulberry32 = seed => () => {
  seed = (seed + 0x6d2b79f5) | 0;
  let t = seed;
  t = Math.imul(t ^ (t >>> 15), t | 1);
  t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
  return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
};

const span = (first, last) => {
  const from = first.codePointAt(0);
  return Array.from({length: last.codePointAt(0) - from + 1}, (_, i) =>
    String.fromCodePoint(from + i)
  );
};

const LETTERS = {
  ASCII: span('a', 'z'),
  Cyrillic: span('а', 'я'),
  Chinese: span('一', '俿'),
  emoji: span('😀', '😿')
};

// each class accepts every character of its text
export const CLASSES = {
  ASCII: {small: 'a-z', native: '\\p{L}', expanded: '\\p{Alphabetic}'},
  Cyrillic: {small: 'а-я', native: '\\p{L}', expanded: '\\p{Alphabetic}'},
  Chinese: {small: '一-俿', native: '\\p{L}', expanded: '\\p{Alphabetic}'},
  emoji: {small: '😀-😿', native: '\\p{So}', expanded: '\\p{Emoji}'}
};

export const makeText = (kind, length) => {
  const letters = LETTERS[kind];
  const next = mulberry32(1);
  const out = [];
  let left = 0;
  while (out.length < length) {
    if (!left) {
      if (out.length) out.push(' ');
      left = 2 + Math.floor(next() * 9);
    }
    out.push(letters[Math.floor(next() * letters.length)]);
    --left;
  }
  if (out[length - 1] === ' ') out[length - 1] = letters[0];
  return JSON.parse(JSON.stringify(out.slice(0, length).join('')));
};

export const makeWord = (kind, length) =>
  makeText(kind, length).replaceAll(' ', LETTERS[kind][0]);
