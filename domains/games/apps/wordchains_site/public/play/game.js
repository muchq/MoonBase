// Word Chains single-player rules, ported from the iOS app's Models/. Nothing
// here touches the DOM, so test/game.test.mjs runs it under Node.

export const DIFFICULTIES = [
  { letters: 3, label: 'Easy' },
  { letters: 4, label: 'Medium' },
  { letters: 5, label: 'Hard' },
];

export const difficultyLabel = (letters) => DIFFICULTIES.find((d) => d.letters === letters).label;

export const MODES = [
  { id: 'quickPlay', label: 'Quick Play' },
  { id: 'dailyChallenge', label: 'Daily Challenge' },
  { id: 'timeAttack', label: 'Time Attack' },
];

export const modeLabel = (id) => MODES.find((m) => m.id === id).label;

export function parseWords(text) {
  return text.split(/\r?\n/).map((w) => w.trim().toLowerCase()).filter(Boolean);
}

function isOneLetterAway(a, b) {
  if (a.length !== b.length) return false;
  let diff = 0;
  for (let i = 0; i < a.length; i++) if (a[i] !== b[i]) diff++;
  return diff === 1;
}

/// The iOS app's word graph: words sorted, each neighbor list in ascending
/// index order, so breadth-first search visits words in the same order and
/// finds the same paths.
export class WordGraph {
  constructor(words) {
    this.nodes = [...new Set(words)].sort();
    this.index = new Map(this.nodes.map((w, i) => [w, i]));
    this.edges = this.nodes.map(() => []);
    const buckets = new Map();
    this.nodes.forEach((word, i) => {
      for (let k = 0; k < word.length; k++) {
        const key = `${word.length}:${word.slice(0, k)}*${word.slice(k + 1)}`;
        let bucket = buckets.get(key);
        if (!bucket) buckets.set(key, (bucket = []));
        bucket.push(i);
      }
    });
    for (const bucket of buckets.values()) {
      for (const u of bucket) for (const v of bucket) if (u !== v) this.edges[u].push(v);
    }
    for (const list of this.edges) list.sort((a, b) => a - b);
  }

  contains(word) {
    return this.index.has(word);
  }

  shortestPath(start, target, avoiding = []) {
    if (start === target) return [start];
    if (start.length !== target.length) return null;
    const s = this.index.get(start);
    const t = this.index.get(target);
    if (s === undefined || t === undefined) return null;
    const visited = new Set(avoiding.map((w) => this.index.get(w)).filter((i) => i !== undefined));
    visited.add(s);
    const parent = new Map();
    const queue = [s];
    for (let head = 0; head < queue.length; head++) {
      const current = queue[head];
      if (current === t) {
        const path = [];
        for (let node = current; node !== s; node = parent.get(node)) path.push(this.nodes[node]);
        path.push(start);
        return path.reverse();
      }
      for (const n of this.edges[current]) {
        if (!visited.has(n)) {
          visited.add(n);
          parent.set(n, current);
          queue.push(n);
        }
      }
    }
    return null;
  }

  /// The words a puzzle of this length may start or end on, sorted.
  puzzleEnds(letters, list) {
    return this.nodes.filter((w) => w.length === letters && (!list || list.has(w)));
  }
}

/// The local day, as the iOS app names it: 2026-12-04.
export function dayString(date, timeZone) {
  let format = dayFormatters.get(timeZone);
  if (!format) {
    format = new Intl.DateTimeFormat('en-US', {
      timeZone, year: 'numeric', month: '2-digit', day: '2-digit',
    });
    dayFormatters.set(timeZone, format);
  }
  const { year, month, day } = Object.fromEntries(format.formatToParts(date).map((p) => [p.type, p.value]));
  return `${year.padStart(4, '0')}-${month}-${day}`;
}

const dayFormatters = new Map();
const dailyKey = ({ day, letters }) => `${day}.${letters}`;
const U64 = (v) => BigInt.asUintN(64, v);
const lcg = (seed) => U64(seed * 6364136223846793005n + 1442695040888963407n);

export class PuzzleGenerator {
  constructor(graph, ends = null, random = Math.random) {
    this.graph = graph;
    this.random = random;
    this.candidates = new Map(DIFFICULTIES.map((d) => [d.letters, graph.puzzleEnds(d.letters, ends)]));
  }

  randomPuzzle(letters) {
    const candidates = this.candidates.get(letters);
    if (!candidates || candidates.length < 2) return null;
    const pick = () => candidates[Math.floor(this.random() * candidates.length)];
    for (const [tries, accept] of [[100, (n) => n >= 3 && n <= 8], [50, () => true]]) {
      for (let i = 0; i < tries; i++) {
        const start = pick();
        const target = pick();
        if (start === target) continue;
        const path = this.graph.shortestPath(start, target);
        if (path && accept(path.length)) return puzzle(start, target, path.length, letters);
      }
    }
    return null;
  }

  /// Use the same local date and difficulty that identify the saved result.
  dailyPuzzle({ day, letters }) {
    const candidates = this.candidates.get(letters);
    if (!candidates || candidates.length < 2) return null;
    const midnight = Date.parse(`${day}T00:00:00Z`);
    if (!Number.isFinite(midnight)) return null;
    const daysSinceEpoch = BigInt(midnight / 86_400_000);
    let seed = U64(daysSinceEpoch * 2654435761n + BigInt(letters * 7919));
    const count = BigInt(candidates.length);
    // Keep the fallback seeded too. Only the last 50 tries accept any connected pair.
    for (let attempt = 0; attempt < 250; attempt++) {
      seed = lcg(seed);
      const startIdx = Number((seed >> 33n) % count);
      seed = lcg(seed);
      const targetIdx = Number((seed >> 33n) % count);
      if (startIdx === targetIdx) continue;
      const start = candidates[startIdx];
      const target = candidates[targetIdx];
      const path = this.graph.shortestPath(start, target);
      if (path && (attempt >= 200 || (path.length >= 3 && path.length <= 8))) {
        return puzzle(start, target, path.length, letters);
      }
    }
    return null;
  }
}

function puzzle(start, target, optimalLength, letters) {
  return { start, target, optimalLength, optimalSteps: optimalLength - 1, letters };
}

/// Base 100, 50 more for an optimal chain, 10 off per extra word, at least 10.
export function scoreFor(wordsUsed, optimalLength) {
  const optimal = wordsUsed === optimalLength;
  return Math.max(10, 100 + (optimal ? 50 : 0) - Math.max(0, wordsUsed - optimalLength) * 10);
}

export const TIME_ATTACK_SECONDS = { 3: 120, 4: 150, 5: 210 };
/// Points a skip costs, even below zero: a free skip would let a sprint
/// reroll for an easy puzzle.
export const SKIP_PENALTY = 50;
/// Skips a sprint gets: a way past one bad puzzle or two, not a reroll.
const SKIP_LIMIT = 2;
/// How long a solved sprint puzzle stays on screen before the next one.
export const CELEBRATION_MS = 800;

/// Whole seconds as the clock reads them: 0 only once time is up.
export const clockSeconds = (ms) => Math.max(0, Math.ceil(ms / 1000));

const FEEDBACK = {
  notInDictionary: 'Not in dictionary',
  notOneLetterAway: 'Change exactly one letter',
  alreadyUsed: 'Already in the chain',
  gameComplete: 'Puzzle complete',
  noRoute: 'No unused route. Undo to try another path.',
  timeUp: "Time's up",
};

export const REFUSALS = new Set(['notInDictionary', 'notOneLetterAway', 'alreadyUsed', 'wrongLength']);

const STATS_KEY = 'wordChains.soloStats';

const NEW_STATS = () => ({ puzzlesSolved: 0, optimalSolves: 0, bestStreak: 0, totalScore: 0, dailyResults: {} });

/// Saved stats, each field kept only if it has the right type.
function readStats(storage) {
  const stats = NEW_STATS();
  let saved;
  try {
    saved = JSON.parse(storage.getItem(STATS_KEY));
  } catch {
    return stats;
  }
  for (const key of Object.keys(stats)) {
    const value = saved?.[key];
    const ok = key === 'dailyResults'
      ? value && typeof value === 'object' && !Array.isArray(value)
      : Number.isFinite(value);
    if (ok) stats[key] = value;
  }
  return stats;
}

/// Personal bests, one per word length and sprint length.
class TimeAttackBests {
  constructor(storage) {
    this.storage = storage;
  }

  key(letters) {
    return `wordChains.timeAttackBest.${letters}.${TIME_ATTACK_SECONDS[letters]}s`;
  }

  best(letters) {
    return Number(this.storage.getItem(this.key(letters))) || 0;
  }

  record(solved, score, letters) {
    const previous = this.best(letters);
    const isNewBest = score > previous;
    if (isNewBest) this.storage.setItem(this.key(letters), String(score));
    return { solved, score, best: Math.max(previous, score), isNewBest };
  }
}

/// One player's solo session: the iOS GameState. `now` is a monotonic clock
/// in milliseconds; tests pass their own.
export class Game {
  constructor({ storage, generator, now = () => performance.now(), timeZone }) {
    this.storage = storage;
    this.generator = generator;
    this.graph = generator.graph;
    this.now = now;
    this.timeZone = timeZone ?? Intl.DateTimeFormat().resolvedOptions().timeZone;
    this.stats = readStats(storage);
    this.bests = new TimeAttackBests(storage);
    this.mode = 'quickPlay';
    this.letters = 4;
    this.puzzle = null;
    this.chain = [];
    this.isComplete = false;
    this.score = 0;
    this.streak = 0;
    this.lastResult = null;
    this.daily = null;
    this.sprint = null;
    this.summary = null;
  }

  get stepsTaken() {
    return this.chain.length - 1;
  }

  dailyResult(letters, date = new Date()) {
    return this.stats.dailyResults[dailyKey({ day: dayString(date, this.timeZone), letters })] ?? null;
  }

  get result() {
    return {
      chain: [...this.chain],
      optimalSteps: this.puzzle?.optimalSteps ?? 0,
      score: this.score,
      daily: this.daily,
    };
  }

  start(mode, letters, date = new Date()) {
    let puzzle;
    let daily = null;
    if (mode === 'dailyChallenge') {
      daily = { day: dayString(date, this.timeZone), letters };
      if (this.stats.dailyResults[dailyKey(daily)]) return false;
      puzzle = this.generator.dailyPuzzle(daily);
    } else {
      puzzle = this.generator.randomPuzzle(letters);
    }
    if (!puzzle) return false;
    Object.assign(this, {
      mode, letters, daily, puzzle, chain: [puzzle.start],
      isComplete: false, score: 0, lastResult: null, sprint: null, summary: null,
    });
    if (mode === 'timeAttack') {
      this.sprint = { deadline: this.now() + TIME_ATTACK_SECONDS[letters] * 1000, solved: 0, score: 0, skips: 0, advanceAt: null };
    }
    return true;
  }

  submit(word) {
    if (this.sprint && this.now() >= this.sprint.deadline) {
      this.finishSprint();
      return 'timeUp';
    }
    if (this.isComplete) return 'gameComplete';
    const normalized = word.trim().toLowerCase();
    const last = this.chain.at(-1);
    if (!this.puzzle || !last) return 'notInDictionary';
    const refuse = (result) => (this.lastResult = result);
    if (normalized.length !== this.puzzle.letters) return refuse('wrongLength');
    if (this.chain.includes(normalized)) return refuse('alreadyUsed');
    if (!this.graph.contains(normalized)) return refuse('notInDictionary');
    if (!isOneLetterAway(last, normalized)) return refuse('notOneLetterAway');
    this.chain.push(normalized);
    if (normalized === this.puzzle.target) {
      this.completeRound();
      return (this.lastResult = 'reachedTarget');
    }
    return (this.lastResult = 'valid');
  }

  get hintsAllowed() {
    return this.mode === 'quickPlay';
  }

  /// The next word on a shortest route that reuses no word in the chain;
  /// null, with a message, when there is none.
  hint() {
    if (!this.hintsAllowed || this.isComplete || !this.puzzle) return null;
    const path = this.graph.shortestPath(this.chain.at(-1), this.puzzle.target, this.chain.slice(0, -1));
    const next = path && path.length > 1 ? path[1] : null;
    this.lastResult = next ? null : 'noRoute';
    return next;
  }

  get canUndo() {
    return !this.isComplete && this.chain.length > 1;
  }

  undo() {
    if (!this.canUndo) return false;
    this.chain.pop();
    this.lastResult = null;
    return true;
  }

  completeRound() {
    const wordsUsed = this.chain.length;
    const optimal = wordsUsed === this.puzzle.optimalLength;
    this.isComplete = true;
    this.score = scoreFor(wordsUsed, this.puzzle.optimalLength);
    this.streak += 1;
    // Another tab may have saved since this one loaded.
    const s = (this.stats = readStats(this.storage));
    s.puzzlesSolved += 1;
    if (optimal) s.optimalSolves += 1;
    s.bestStreak = Math.max(s.bestStreak, this.streak);
    s.totalScore += this.score;
    if (this.daily) s.dailyResults[dailyKey(this.daily)] = this.result;
    this.storage.setItem(STATS_KEY, JSON.stringify(s));
    if (this.sprint) {
      this.sprint.solved += 1;
      this.sprint.score += this.score;
      this.sprint.advanceAt = this.now() + CELEBRATION_MS;
    }
  }

  get secondsLeft() {
    if (!this.sprint) return 0;
    return this.summary ? 0 : clockSeconds(this.sprint.deadline - this.now());
  }

  /// Ends the sprint at its deadline, else deals the next puzzle once a
  /// solve's celebration is over. The deadline wins a tie.
  tick() {
    if (!this.sprint || this.summary) return;
    const now = this.now();
    if (now >= this.sprint.deadline) return this.finishSprint();
    if (this.sprint.advanceAt !== null && now >= this.sprint.advanceAt) {
      this.sprint.advanceAt = null;
      const puzzle = this.generator.randomPuzzle(this.letters);
      if (!puzzle) return;
      Object.assign(this, { puzzle, chain: [puzzle.start], isComplete: false, score: 0, lastResult: null });
    }
  }

  get canSkip() {
    return !!this.sprint && this.sprint.skips < SKIP_LIMIT && !this.isComplete;
  }

  /// Passes over the sprint's puzzle in play for the next one, at a cost.
  /// Not while a solve is celebrated, nor once time is up or the sprint's
  /// skips are spent.
  skip() {
    if (!this.canSkip) return false;
    if (this.now() >= this.sprint.deadline) {
      this.finishSprint();
      return false;
    }
    const puzzle = this.generator.randomPuzzle(this.letters);
    if (!puzzle) return false;
    this.sprint.skips += 1;
    this.sprint.score -= SKIP_PENALTY;
    Object.assign(this, { puzzle, chain: [puzzle.start], isComplete: false, score: 0, lastResult: 'skipped' });
    return true;
  }

  finishSprint() {
    if (!this.sprint || this.summary) return;
    this.isComplete = true;
    this.lastResult = 'timeUp';
    this.summary = this.bests.record(this.sprint.solved, this.sprint.score, this.letters);
  }

  get feedback() {
    if (this.lastResult === 'wrongLength') return `Must be ${this.letters} letters`;
    if (this.lastResult === 'skipped') {
      const left = SKIP_LIMIT - this.sprint.skips;
      return `Skipped, −${SKIP_PENALTY} points. ${left === 0 ? 'No skips left' : left === 1 ? '1 skip left' : `${left} skips left`}`;
    }
    return FEEDBACK[this.lastResult] ?? '';
  }
}

export function shareTitle(result) {
  return result.daily
    ? `Word Chains Daily Challenge · ${result.daily.day} · ${difficultyLabel(result.daily.letters)}`
    : null;
}

export function shareText(result) {
  const title = shareTitle(result);
  if (!title) return null;
  const steps = Math.max(0, result.chain.length - 1);
  const tiles = result.chain.slice(1).map((next, i) => {
    const previous = result.chain[i];
    return [...next].map((c, k) => (c === previous[k] ? '⬜' : '🟩')).join('');
  });
  return `${title}\n${steps} ${steps === 1 ? 'move' : 'moves'} · ${result.score} points\n\n${tiles.join('\n')}`;
}

/// A shortest chain between the same words, offered after a daily solved in
/// more moves than it needed; null otherwise.
export function bestPath(result, graph) {
  if (!result.daily || result.chain.length - 1 <= result.optimalSteps) return null;
  return graph.shortestPath(result.chain[0], result.chain.at(-1));
}

// MARK: - Definitions, as the iOS app's Definitions.swift shows them.

const QUIPS = [
  'A real word, we promise. What it means is between you and it.',
  'Definition withheld on the advice of counsel.',
  'Means exactly what you think it means. Probably.',
  'Legal in word games, mysterious everywhere else.',
  'Our lexicographers are still arguing about this one.',
  'We looked it up. It looked back.',
  'Ancient word. Its meaning fell off a ladder.',
  'Too obscure to define, not too obscure to play.',
];

/// definitions.json: word -> [part of speech, gloss] or [part of speech, gloss, base].
export function parseDefinitions(text) {
  const entries = {};
  for (const [word, v] of Object.entries(JSON.parse(text))) {
    if (Array.isArray(v) && v.length >= 2) entries[word] = { partOfSpeech: v[0], gloss: v[1], base: v[2] ?? null };
  }
  return entries;
}

/// What tapping a word shows: its gloss, or a quip for a word WordNet lacks.
export function definitionCard(word, entries, pick = (quips) => quips[Math.floor(Math.random() * quips.length)]) {
  word = word.toLowerCase();
  const entry = Object.hasOwn(entries, word) ? entries[word] : null;
  if (!entry) return { word, note: null, text: pick(QUIPS), known: false };
  const note = entry.base ? `${entry.partOfSpeech} · form of ${entry.base}` : entry.partOfSpeech;
  return { word, note, text: entry.gloss, known: true };
}

// MARK: - Sound, synthesized exactly as GameSoundWaveform does on iOS.

const pitchFor = (steps) => 150 + 110 * (1 - Math.exp(-Math.max(0, steps) / 18));

const note = (pitch, o = {}) => ({ pitch, bend: 0, volume: 0.2, duration: 0.1, brightness: 0.48, ...o });

export function soundNotes(cue, steps = 0) {
  const p = pitchFor(steps);
  switch (cue) {
    case 'step': return [note(p, { bend: -p * 0.04 })];
    case 'takeback': return [note(p, { bend: p * 0.12, volume: 0.15, brightness: 0.25 })];
    case 'refusal': return [
      note(137, { bend: 14, volume: 0.13, duration: 0.06, brightness: 0.18 }),
      note(112, { bend: 9, volume: 0.1, duration: 0.07, brightness: 0.14 }),
    ];
    case 'target': return [
      note(p, { volume: 0.19, duration: 0.075 }),
      note(p * 1.5, { volume: 0.17, duration: 0.085, brightness: 0.7 }),
      note(p * 2, { volume: 0.16, duration: 0.14, brightness: 0.85 }),
    ];
    default: return [];
  }
}

/// The sound for a submit result, as GameSound.cue picks it.
export function cueFor(result) {
  if (result === 'valid') return 'step';
  if (result === 'reachedTarget') return 'target';
  if (REFUSALS.has(result)) return 'refusal';
  return null;
}

export function renderNotes(notes, rate) {
  const gap = Math.floor(rate * 0.025);
  const frames = notes.map((n) => Math.floor(rate * n.duration));
  const out = new Float32Array(frames.reduce((a, b) => a + b, 0) + Math.max(0, notes.length - 1) * gap);
  let offset = 0;
  notes.forEach((n, i) => {
    if (i > 0) offset += gap;
    let phase = 0;
    for (let f = 0; f < frames[i]; f++) {
      const time = f / rate;
      const release = 1 - time / n.duration;
      phase += (2 * Math.PI * (n.pitch + n.bend * release * release)) / rate;
      const attack = Math.min(1, time / 0.005);
      const resonance = Math.sin(phase) + 0.24 * Math.sin(2 * phase);
      const strike = 0.52 * Math.sin(2.76 * phase) + 0.28 * Math.sin(4.08 * phase) + 0.2 * Math.sin(5.41 * phase);
      const tone = resonance + n.brightness * Math.exp(-time / 0.023) * strike;
      out[offset + f] = tone * attack * attack * release * release * n.volume;
    }
    offset += frames[i];
  });
  return out;
}
