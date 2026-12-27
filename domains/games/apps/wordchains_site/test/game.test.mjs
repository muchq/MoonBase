import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import {
  Game, PuzzleGenerator, WordGraph, bestPath, clockSeconds, dayString, definitionCard, parseDefinitions, parseWords,
  renderNotes, scoreFor, shareText, soundNotes,
} from '../public/play/game.js';

const read = (name) => readFileSync(new URL(`../public/play/${name}`, import.meta.url), 'utf8');

// The iOS PuzzleGeneratorTests ring: every pair joined within a few steps.
const RING = ['bat', 'cat', 'cot', 'cog', 'dog', 'dot', 'hot', 'hat'];
const ring = () => new WordGraph(RING);

class MemoryStorage {
  items = new Map();
  getItem(k) { return this.items.get(k) ?? null; }
  setItem(k, v) { this.items.set(k, String(v)); }
}

// Random puzzles alternate between the first and middle words: bat → dog.
const alternating = () => {
  let i = 0;
  return () => (i++ % 2) / 2;
};

function game({ storage = new MemoryStorage(), clock = { t: 0 }, random = alternating() } = {}) {
  const generator = new PuzzleGenerator(ring(), null, random);
  return new Game({ storage, generator, now: () => clock.t, timeZone: 'UTC' });
}

const rows = (name) => readFileSync(new URL(name, import.meta.url), 'utf8')
  .split('\n').filter((line) => line && !line.startsWith('#')).map((line) => line.split('\t'));

// Shared with DailyPuzzleTest in libs/wordchains_kt and, by the check below, with
// iOS. These cover local dates near midnight and a trip from New York to Lisbon.
const DAILY_VECTORS = rows('daily_vectors.tsv')
  .map(([at, timeZone, day, start, target]) => ({ at: Number(at), timeZone, day, start, target }));

test('the daily puzzle matches the iOS app', () => {
  const generator = new PuzzleGenerator(ring(), null, () => assert.fail('daily fell back to random'));
  for (const v of DAILY_VECTORS) {
    const date = new Date(v.at * 1000);
    const day = dayString(date, v.timeZone);
    const puzzle = generator.dailyPuzzle({ day, letters: 3 });
    assert.deepEqual([puzzle.start, puzzle.target], [v.start, v.target], `${v.timeZone} ${v.at}`);
    assert.equal(day, v.day);
  }
});

test('the iOS test pins the same daily vectors', () => {
  const swift = readFileSync(new URL('../../wordchains_ios/Tests/PuzzleGeneratorTests.swift', import.meta.url), 'utf8');
  const rows = [...swift.matchAll(/\(([\d_]+), "([^"]+)", "([^"]+)", "([a-z]+)", "([a-z]+)"\)/g)].map((m) => ({
    at: Number(m[1].replaceAll('_', '')), timeZone: m[2], day: m[3], start: m[4], target: m[5],
  }));
  assert.deepEqual(rows, DAILY_VECTORS);
});

test('the shipped word lists deal the same daily puzzles as Android', () => {
  const generator = new PuzzleGenerator(
    new WordGraph(parseWords(read('words.txt'))), new Set(parseWords(read('common_words.txt'))),
  );
  const dealt = rows('daily_puzzles.tsv').map(([day, letters, ...expected]) => {
    const p = generator.dailyPuzzle({ day, letters: Number(letters) });
    assert.deepEqual([p.start, p.target, String(p.optimalLength)], expected, `${day} ${letters}`);
    return letters;
  });
  assert.deepEqual([...new Set(dealt)], ['3', '4', '5']);
});

test('graph neighbors are in ascending word order, as the generated graph sorts them', () => {
  const g = ring();
  assert.deepEqual(g.nodes, [...RING].sort());
  assert.deepEqual(g.edges[g.index.get('cot')].map((i) => g.nodes[i]), ['cat', 'cog', 'dot', 'hot']);
});

test('shortest path avoids words already in the chain', () => {
  const g = ring();
  assert.deepEqual(g.shortestPath('cat', 'dog'), ['cat', 'cot', 'cog', 'dog']);
  assert.deepEqual(g.shortestPath('cat', 'dog', ['cot']), ['cat', 'hat', 'hot', 'dot', 'dog']);
  assert.equal(g.shortestPath('cat', 'dogs'), null);
});

test('the shipped word lists build puzzles from common words only', () => {
  const graph = new WordGraph(parseWords(read('words.txt')));
  const ends = new Set(parseWords(read('common_words.txt')));
  const generator = new PuzzleGenerator(graph, ends);
  for (const letters of [3, 4, 5]) {
    const daily = generator.dailyPuzzle({ day: '2026-12-04', letters });
    for (const p of [daily, generator.randomPuzzle(letters)]) {
      assert.ok(ends.has(p.start) && ends.has(p.target), `${p.start} ${p.target}`);
      assert.equal(p.start.length, letters);
      assert.ok(p.optimalLength >= 3 && p.optimalLength <= 8);
      assert.equal(graph.shortestPath(p.start, p.target).length, p.optimalLength);
    }
  }
});

test('the daily fallback also uses the saved day and difficulty', () => {
  const graph = new WordGraph(['cat', 'cot']);
  const generator = new PuzzleGenerator(graph, null, () => assert.fail('daily used random selection'));
  for (const [day, start, target] of rows('daily_fallbacks.tsv')) {
    const puzzle = generator.dailyPuzzle({ day, letters: 3 });
    assert.deepEqual([puzzle.start, puzzle.target, puzzle.optimalLength], [start, target, 2], day);
  }
});

test('the daily puzzle rejects a malformed saved day', () => {
  const generator = new PuzzleGenerator(ring(), null, () => assert.fail('daily used random selection'));
  for (const day of ['', 'not-a-day', '2026-13-40', '12/07/2026']) {
    assert.equal(generator.dailyPuzzle({ day, letters: 3 }), null, day);
  }
  assert.ok(generator.dailyPuzzle({ day: '2026-12-07', letters: 3 }));
});

test('the Medium daily advances while traveling from New York to Lisbon', () => {
  const graph = new WordGraph(parseWords(read('words.txt')));
  const generator = new PuzzleGenerator(graph, new Set(parseWords(read('common_words.txt'))));
  const newYork = new Game({ storage: new MemoryStorage(), generator, timeZone: 'America/New_York' });
  const lisbon = new Game({ storage: new MemoryStorage(), generator, timeZone: 'Europe/Lisbon' });
  assert.ok(newYork.start('dailyChallenge', 4, new Date('2026-12-06T12:00:00Z')));
  assert.deepEqual([newYork.puzzle.start, newYork.puzzle.target], ['vile', 'swap']);
  const nextDay = new Date('2026-12-07T12:00:00Z');
  assert.ok(newYork.start('dailyChallenge', 4, nextDay));
  assert.ok(lisbon.start('dailyChallenge', 4, nextDay));
  assert.notDeepEqual([lisbon.puzzle.start, lisbon.puzzle.target], ['vile', 'swap']);
  assert.deepEqual(lisbon.puzzle, newYork.puzzle);
});

test('scoring rewards the final chain: 150 optimal, 10 off per extra word, at least 10', () => {
  assert.equal(scoreFor(4, 4), 150);
  assert.equal(scoreFor(5, 4), 90);
  assert.equal(scoreFor(30, 4), 10);
});

test('submit refuses bad words in the iOS order and says why', () => {
  const g = game();
  assert.ok(g.start('quickPlay', 3));
  assert.equal(g.puzzle.start, 'bat');
  assert.equal(g.submit('cats'), 'wrongLength');
  assert.equal(g.feedback, 'Must be 3 letters');
  assert.equal(g.submit('bat'), 'alreadyUsed');
  assert.equal(g.submit('zzz'), 'notInDictionary');
  assert.equal(g.submit('cot'), 'notOneLetterAway');
  assert.equal(g.feedback, 'Change exactly one letter');
  assert.equal(g.submit(' CAT '), 'valid');
  assert.deepEqual(g.chain, ['bat', 'cat']);
  assert.equal(g.feedback, '');
});

test('solving records stats, and a streak runs across puzzles', () => {
  const storage = new MemoryStorage();
  const g = game({ storage });
  g.start('quickPlay', 3);
  const path = g.graph.shortestPath(g.puzzle.start, g.puzzle.target);
  for (const w of path.slice(1, -1)) assert.equal(g.submit(w), 'valid');
  assert.equal(g.submit(path.at(-1)), 'reachedTarget');
  assert.equal(g.score, 150);
  assert.equal(g.submit('cat'), 'gameComplete');
  g.start('quickPlay', 3);
  g.graph.shortestPath(g.puzzle.start, g.puzzle.target).slice(1).forEach((w) => g.submit(w));
  const saved = JSON.parse(storage.getItem('wordChains.soloStats'));
  assert.deepEqual([saved.puzzlesSolved, saved.optimalSolves, saved.bestStreak, saved.totalScore], [2, 2, 2, 300]);
  assert.equal(game({ storage }).stats.puzzlesSolved, 2);
});

test('a solve in another tab is kept, not overwritten', () => {
  const storage = new MemoryStorage();
  const today = new Date(1_700_000_000_000);
  const a = game({ storage });
  const b = game({ storage });
  a.start('dailyChallenge', 3, today);
  a.graph.shortestPath(a.puzzle.start, a.puzzle.target).slice(1).forEach((w) => a.submit(w));
  b.start('quickPlay', 3);
  b.graph.shortestPath(b.puzzle.start, b.puzzle.target).slice(1).forEach((w) => b.submit(w));
  const reloaded = game({ storage });
  assert.equal(reloaded.stats.puzzlesSolved, 2);
  assert.ok(reloaded.dailyResult(3, today));
  assert.equal(b.start('dailyChallenge', 3, today), false);
});

test('malformed saved stats fall back field by field', () => {
  const storage = new MemoryStorage();
  storage.setItem('wordChains.soloStats', '{"dailyResults":null,"puzzlesSolved":"x","totalScore":40}');
  const g = game({ storage });
  assert.equal(g.dailyResult(3, new Date()), null);
  assert.deepEqual([g.stats.puzzlesSolved, g.stats.totalScore], [0, 40]);
  storage.setItem('wordChains.soloStats', '{not json');
  assert.equal(game({ storage }).stats.puzzlesSolved, 0);
});

test('hints only in Quick Play, never reusing a chain word, with a message when none is left', () => {
  const g = game();
  g.start('quickPlay', 3);
  assert.equal(g.hint(), g.graph.shortestPath(g.puzzle.start, g.puzzle.target)[1]);
  g.start('dailyChallenge', 3, new Date(1_700_000_000_000));
  assert.equal(g.hint(), null);
  g.mode = 'quickPlay';
  // From hat, with cat and hot both used, only a route through the chain remains.
  g.chain = ['cat', 'hot', 'hat'];
  g.puzzle = { ...g.puzzle, target: 'dog' };
  assert.equal(g.hint(), null);
  assert.equal(g.feedback, 'No unused route. Undo to try another path.');
});

test('undo takes back a word and is free', () => {
  const g = game();
  g.start('quickPlay', 3);
  assert.equal(g.canUndo, false);
  g.submit('cat');
  assert.ok(g.undo());
  assert.deepEqual(g.chain, ['bat']);
});

test('a solved daily cannot be replayed, survives a reload, and is per day and length', () => {
  const storage = new MemoryStorage();
  const today = new Date(1_700_000_000_000);
  const g = game({ storage });
  assert.ok(g.start('dailyChallenge', 3, today));
  g.graph.shortestPath(g.puzzle.start, g.puzzle.target).slice(1).forEach((w) => g.submit(w));
  assert.equal(g.start('dailyChallenge', 3, today), false);
  const reloaded = game({ storage });
  assert.equal(reloaded.start('dailyChallenge', 3, today), false);
  assert.deepEqual(reloaded.dailyResult(3, today).chain, ['hat', 'hot', 'dot', 'dog']);
  assert.ok(reloaded.start('dailyChallenge', 3, new Date(today.getTime() + 86_400_000)));
});

test('share text matches the iOS format', () => {
  const text = shareText({
    chain: ['cat', 'cot', 'cog', 'dog'], optimalSteps: 3, score: 150, daily: { day: '2023-11-14', letters: 3 },
  });
  assert.equal(text, 'Word Chains Daily Challenge · 2023-11-14 · Easy\n3 moves · 150 points\n\n⬜🟩⬜\n⬜⬜🟩\n🟩⬜⬜');
  assert.equal(shareText({ chain: ['cat', 'cot'], optimalSteps: 1, score: 150, daily: null }), null);
});

test('time attack: solves count, the next puzzle follows the celebration, the deadline ends it', () => {
  const storage = new MemoryStorage();
  const clock = { t: 0 };
  const g = game({ storage, clock });
  g.start('timeAttack', 3);
  assert.equal(g.secondsLeft, 120);
  assert.equal(g.hint(), null);
  g.graph.shortestPath(g.puzzle.start, g.puzzle.target).slice(1).forEach((w) => g.submit(w));
  assert.deepEqual([g.sprint.solved, g.sprint.score, g.isComplete], [1, 150, true]);
  clock.t = 799;
  g.tick();
  assert.ok(g.isComplete);
  clock.t = 800;
  g.tick();
  assert.deepEqual([g.isComplete, g.chain.length], [false, 1]);
  clock.t = 119_001;
  assert.equal(g.secondsLeft, 1);
  clock.t = 120_000;
  assert.equal(g.submit('cat'), 'timeUp');
  assert.deepEqual(g.summary, { solved: 1, score: 150, best: 150, isNewBest: true });
  assert.equal(storage.getItem('wordChains.timeAttackBest.3.120s'), '150');
  g.start('timeAttack', 3);
  clock.t += 120_000;
  g.tick();
  assert.deepEqual(g.summary, { solved: 0, score: 0, best: 150, isNewBest: false });
});

test('a time attack skip deals a new puzzle for 50 points, even below zero, twice a sprint', () => {
  // Deals bat → dog, then cat → dot.
  const picks = [0, 0.5, 0.13, 0.63];
  let i = 0;
  const g = game({ random: () => picks[i++ % picks.length] });
  g.start('timeAttack', 3);
  g.submit('cat');
  assert.ok(g.canSkip);
  assert.ok(g.skip());
  assert.deepEqual([g.puzzle.start, g.puzzle.target], ['cat', 'dot'], 'a new puzzle, not the same one reset');
  assert.deepEqual([g.chain, g.sprint.score, g.lastResult], [['cat'], -50, 'skipped']);
  assert.equal(g.feedback, 'Skipped, −50 points. 1 skip left');
  assert.ok(g.skip());
  assert.equal(g.feedback, 'Skipped, −50 points. No skips left');
  assert.equal(g.canSkip, false);
  assert.equal(g.skip(), false);
  assert.equal(g.sprint.score, -100);
});

test('no skip in quick play or the daily, during a solve\'s celebration, or past the deadline', () => {
  const clock = { t: 0 };
  const g = game({ clock });
  g.start('quickPlay', 3);
  assert.equal(g.skip(), false);
  g.start('dailyChallenge', 3, new Date(1_700_000_000_000));
  assert.deepEqual([g.canSkip, g.skip()], [false, false]);
  g.start('timeAttack', 3);
  g.graph.shortestPath(g.puzzle.start, g.puzzle.target).slice(1).forEach((w) => g.submit(w));
  assert.equal(g.skip(), false);
  g.start('timeAttack', 3);
  clock.t += 120_000;
  assert.equal(g.skip(), false);
  assert.deepEqual([g.sprint.score, g.summary?.score], [0, 0]);
});

test('a daily solved the long way offers a shortest chain between the same words', () => {
  const graph = ring();
  const daily = { day: '2023-11-14', letters: 3 };
  const long = { chain: ['cat', 'bat', 'hat', 'hot', 'dot', 'dog'], optimalSteps: 3, score: 130, daily };
  assert.deepEqual(bestPath(long, graph), ['cat', 'cot', 'cog', 'dog']);
});

test('an optimal daily, or any other mode, offers no best path', () => {
  const graph = ring();
  const daily = { day: '2023-11-14', letters: 3 };
  assert.equal(bestPath({ chain: ['cat', 'cot', 'dot', 'dog'], optimalSteps: 3, score: 150, daily }, graph), null);
  assert.equal(bestPath({ chain: ['cat', 'bat', 'hat', 'hot', 'dot', 'dog'], optimalSteps: 3, score: 130, daily: null }, graph), null);
});

test('a definition card shows the gloss, the form a word is defined through, or a quip', () => {
  const entries = parseDefinitions('{"dog":["noun","a domesticated canid"],"dogs":["noun","a domesticated canid","dog"],"bad":["x"]}');
  assert.deepEqual(definitionCard('DOG', entries, () => 'q'), { word: 'dog', note: 'noun', text: 'a domesticated canid', known: true });
  assert.deepEqual(definitionCard('dogs', entries, () => 'q'), { word: 'dogs', note: 'noun · form of dog', text: 'a domesticated canid', known: true });
  assert.deepEqual(definitionCard('bad', entries, () => 'q'), { word: 'bad', note: null, text: 'q', known: false });
});

test('the quips match the iOS app', () => {
  const swift = readFileSync(new URL('../../wordchains_ios/Sources/Models/Definitions.swift', import.meta.url), 'utf8');
  const quips = [...swift.matchAll(/^ {8}"(.+)",$/gm)].map((m) => m[1]);
  assert.ok(quips.length >= 5);
  const card = (i) => definitionCard('zzz', {}, (list) => list[i]);
  assert.deepEqual(quips.map((_, i) => card(i).text), quips);
});

test('the clock reads whole seconds and 0 only once time is up', () => {
  assert.equal(clockSeconds(1), 1);
  assert.equal(clockSeconds(1000), 1);
  assert.equal(clockSeconds(0), 0);
  assert.equal(clockSeconds(-5), 0);
});

test('sound cues render to the iOS waveform length', () => {
  // Two notes of 60 and 70 ms with a 25 ms gap, at 24 kHz.
  const samples = renderNotes(soundNotes('refusal'), 24_000);
  assert.equal(samples.length, 1440 + 600 + 1680);
  assert.ok(samples.every((s) => Math.abs(s) < 1));
});
