// The iOS app's single-player screens, for the browser. Rules live in game.js.
import {
  DIFFICULTIES, Game, MODES, PuzzleGenerator, REFUSALS, SKIP_PENALTY, TIME_ATTACK_SECONDS, WordGraph, bestPath, cueFor,
  definitionCard, difficultyLabel, modeLabel, parseDefinitions, parseWords, renderNotes, shareText, shareTitle, soundNotes,
} from '/play/game.js';

const APP_STORE = 'https://apps.apple.com/us/app/word-chains-ladder-race/id6838864479';

// MARK: - Icons (24 × 24, stroked like SF Symbols)

const PATHS = {
  menu: '<path d="M4 7h16M4 12h16M4 17h16"/>',
  shuffle: '<path d="M3 7h3.5c2.2 0 3.4 1.2 4.6 3.4l1.8 3.2c1.2 2.2 2.4 3.4 4.6 3.4H21"/><path d="M3 17h3.5c1.5 0 2.5-.6 3.4-1.7M14.1 8.7C15 7.6 16 7 17.5 7H21"/><path d="m18 4 3 3-3 3M18 14l3 3-3 3"/>',
  calendar: '<rect x="3.5" y="5" width="17" height="15.5" rx="2.5"/><path d="M3.5 10h17M8 3v4M16 3v4"/><path d="M7.5 13.5h2M11 13.5h2M14.5 13.5h2M7.5 16.5h2M11 16.5h2"/>',
  timer: '<circle cx="12" cy="13.5" r="7.5"/><path d="M12 13.5V9.5M10 2.5h4M18.5 6l1.5-1.5"/>',
  check: '<path d="m5 12.5 4.5 4.5L19 7.5"/>',
  checkCircle: '<circle cx="12" cy="12" r="9.5" fill="currentColor" stroke="none"/><path d="m7.5 12.2 3 3 6-6" stroke="var(--card)"/>',
  checkOutline: '<circle cx="12" cy="12" r="9"/><path d="m8 12.2 2.8 2.8L16.2 9.5"/>',
  play: '<path d="M7 4.5v15l12.5-7.5z" fill="currentColor"/>',
  people: '<circle cx="12" cy="8" r="3"/><circle cx="5" cy="10" r="2.2"/><circle cx="19" cy="10" r="2.2"/><path d="M6.5 19c0-3 2.5-5.5 5.5-5.5s5.5 2.5 5.5 5.5zM1.5 18c0-2 1.6-3.8 3.5-3.8M22.5 18c0-2-1.6-3.8-3.5-3.8" fill="currentColor"/>',
  info: '<circle cx="12" cy="12" r="9.5"/><path d="M12 11v6M12 7.5v.5"/>',
  sliders: '<path d="M4 7h9M17 7h3M4 17h3M11 17h9"/><circle cx="15" cy="7" r="2"/><circle cx="9" cy="17" r="2"/>',
  question: '<circle cx="12" cy="12" r="9.5"/><path d="M9.5 9.5a2.5 2.5 0 1 1 3.5 2.3c-.6.3-1 .9-1 1.6v.6M12 17v.5"/>',
  back: '<path d="M15 4.5 7.5 12l7.5 7.5"/>',
  arrowRight: '<path d="M4 12h15M13 6l6 6-6 6"/>',
  arrowDown: '<path d="M12 4v15M6 13l6 6 6-6"/>',
  arrowUp: '<path d="M12 20V5M6 11l6-6 6 6"/>',
  undo: '<path d="M9 14 4 9l5-5"/><path d="M4 9h10.5a5.5 5.5 0 0 1 0 11H11"/>',
  bulb: '<path d="M9 18h6M10 21h4M12 3a6 6 0 0 0-3.5 10.9c.6.5 1 1.2 1 2V16h5v-.1c0-.8.4-1.5 1-2A6 6 0 0 0 12 3z" fill="currentColor"/>',
  walk: '<circle cx="13" cy="4.5" r="1.8" fill="currentColor"/><path d="m9 21 2.5-6.5L14 17v4M11.5 14.5 12.5 9l3 3 3 1M12.5 9 9 10.5 7.5 13.5"/>',
  star: '<path d="m12 3 2.7 5.6 6.1.8-4.5 4.2 1.1 6.1L12 16.8l-5.4 2.9 1.1-6.1-4.5-4.2 6.1-.8z"/>',
  flame: '<path d="M12 21.5c-3.9 0-6.5-2.6-6.5-6.2 0-4.1 3.3-6.1 4-10.3 2.6 1.5 4 3.8 4.2 6.2.9-.5 1.6-1.4 1.9-2.6 1.9 1.7 2.9 4.2 2.9 6.7 0 3.6-2.6 6.2-6.5 6.2z"/>',
  bolt: '<path d="M13 2 4.5 13.5H11L10 22l9.5-12H13z" fill="currentColor"/>',
  trophy: '<path d="M7 4h10v5a5 5 0 0 1-10 0zM12 14v4M8 21h8M9.5 18h5M7 6H4v1.5A3.5 3.5 0 0 0 7.5 11M17 6h3v1.5a3.5 3.5 0 0 1-3.5 3.5" fill="currentColor"/>',
  share: '<path d="M12 15V3M7.5 7.5 12 3l4.5 4.5M8 10.5H6.5A1.5 1.5 0 0 0 5 12v7.5A1.5 1.5 0 0 0 6.5 21h11a1.5 1.5 0 0 0 1.5-1.5V12a1.5 1.5 0 0 0-1.5-1.5H16"/>',
  refresh: '<path d="M20 11a8 8 0 1 0-2.3 5.7M20 4v7h-7"/>',
  book: '<path d="M4 5.5A2.5 2.5 0 0 1 6.5 3H20v15H6.5A2.5 2.5 0 0 0 4 20.5zM4 20.5A2.5 2.5 0 0 0 6.5 23H20v-5"/>',
  one: '<circle cx="12" cy="12" r="9.5"/><path d="M10 8.5 12.5 7v10"/>',
  ruler: '<rect x="2.5" y="8" width="19" height="8" rx="1.5"/><path d="M6.5 8v3M10.5 8v4M14.5 8v3M18.5 8v4"/>',
  noBulb: '<path d="M9 18h6M10 21h4M8.5 13.9A6 6 0 0 1 16.8 5.4M18 9a6 6 0 0 1-2.5 4.9c-.6.5-1 1.2-1 2V16h-5M3 3l18 18"/>',
  skip: '<path d="M5 5.5v13l9-6.5z" fill="currentColor"/><path d="M18 5.5v13" stroke-width="2.6"/>',
  warn: '<path d="M12 3.5 2 20.5h20z"/><path d="M12 10v4.5M12 17.5v.5"/>',
};

const icon = (name, size = 20, weight = 2.2) =>
  `<svg width="${size}" height="${size}" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="${weight}" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true">${PATHS[name]}</svg>`;

const MODE_ICONS = { quickPlay: 'shuffle', dailyChallenge: 'calendar', timeAttack: 'timer' };
const FEEDBACK_ICONS = { notInDictionary: 'book', notOneLetterAway: 'one', alreadyUsed: 'undo', wrongLength: 'ruler', noRoute: 'noBulb', skipped: 'skip' };

// MARK: - Settings, sound and haptics

const storage = (() => {
  try {
    localStorage.setItem('wordChains.probe', '1');
    localStorage.removeItem('wordChains.probe');
    return localStorage;
  } catch {
    const items = new Map();
    return { getItem: (k) => items.get(k) ?? null, setItem: (k, v) => items.set(k, String(v)), removeItem: (k) => items.delete(k) };
  }
})();

const SETTINGS = {
  sound: 'wordChains.soundEffectsEnabled',
  haptics: 'wordChains.hapticsEnabled',
  reduceMotion: 'wordChains.reduceMotion',
};
const setting = (key, fallback) => {
  const raw = storage.getItem(SETTINGS[key]);
  return raw === null ? fallback : raw === 'true';
};
const systemReduceMotion = matchMedia('(prefers-reduced-motion: reduce)');
const canVibrate = typeof navigator.vibrate === 'function';
const reduceMotion = () => systemReduceMotion.matches || setting('reduceMotion', false);
const applyMotion = () => document.documentElement.classList.toggle('reduce-motion', reduceMotion());
systemReduceMotion.addEventListener?.('change', applyMotion);
applyMotion();

let audio;
let playing = [];
function play(cue, steps) {
  if (setting('sound', true)) {
    try {
      audio ??= new AudioContext();
      if (audio.state === 'suspended') audio.resume();
      const samples = renderNotes(soundNotes(cue, steps), audio.sampleRate);
      const buffer = audio.createBuffer(1, samples.length, audio.sampleRate);
      buffer.copyToChannel(samples, 0);
      const source = audio.createBufferSource();
      const gain = audio.createGain();
      source.buffer = buffer;
      source.connect(gain).connect(audio.destination);
      // A new cue can start immediately while the earlier one fades out.
      for (const g of playing) g.gain.setTargetAtTime(0, audio.currentTime, 0.007);
      playing = [gain];
      source.start();
    } catch {
      // Sound is optional feedback.
    }
  }
  if (canVibrate && setting('haptics', true)) {
    const pattern = { step: 8, takeback: 5, refusal: [20, 40, 20], target: [10, 30, 25] }[cue];
    if (pattern) navigator.vibrate(pattern);
  }
}

const announcer = document.getElementById('announcer');
const announce = (text) => {
  announcer.textContent = '';
  requestAnimationFrame(() => (announcer.textContent = text));
};

// MARK: - Screens

const app = document.getElementById('app');
let game;
let ui = { mode: 'quickPlay', letters: 4 };
let cleanup = () => {};

function show(html, after) {
  closeDefinition();
  cleanup();
  cleanup = () => {};
  document.documentElement.classList.remove('in-game');
  app.innerHTML = html;
  window.scrollTo(0, 0);
  after?.();
}

/// Screens past the menu push a history entry, so Back returns to the menu.
function navigate(render) {
  if (history.state?.screen !== 'inner') history.pushState({ screen: 'inner' }, '');
  render();
}

function toMenu() {
  if (history.state?.screen === 'inner') history.back();
  else renderMenu();
}

addEventListener('popstate', () => renderMenu());

function renderMenu() {
  const today = new Date();
  const solved = (letters) => game.dailyResult(letters, today) !== null;
  const viewResult = () => ui.mode === 'dailyChallenge' && solved(ui.letters);
  let rise = 0;
  const r = () => `rise" style="--i:${rise++}`;
  show(`
    <main class="screen">
      <div class="column">
        <header class="menu-header ${r()}">
          <div class="title-row">
            <div class="menu-anchor">
              <button class="icon-button" id="menu-open" aria-label="Menu" aria-haspopup="menu" aria-expanded="false">${icon('menu', 22)}</button>
            </div>
            <h1 class="title">Word Chains</h1>
            <span></span>
          </div>
          <p class="body secondary">Change one letter at a time</p>
        </header>
        <section class="card ${r()}" aria-labelledby="mode-caption">
          <h2 class="caption" id="mode-caption">Game Mode</h2>
          <div class="modes">
            ${MODES.map((m) => `
              <button class="mode" data-mode="${m.id}" aria-pressed="${ui.mode === m.id}">
                <span class="mode-icon">${icon(MODE_ICONS[m.id])}${m.id === 'dailyChallenge' && solved(ui.letters) ? `<span class="solved-badge">${icon('check', 10, 3.5)}</span>` : ''}</span>
                <span class="mode-name">${m.label}${m.id === 'dailyChallenge' && solved(ui.letters) ? '<span class="visually-hidden">, solved today</span>' : ''}</span>
                <span class="mode-check">${icon('checkCircle', 22, 2.4)}</span>
              </button>`).join('')}
          </div>
        </section>
        <section class="card ${r()}" aria-labelledby="difficulty-caption">
          <h2 class="caption" id="difficulty-caption">Difficulty</h2>
          <div class="difficulties">
            ${DIFFICULTIES.map((d) => `
              <button class="difficulty d${d.letters}" data-letters="${d.letters}" aria-pressed="${ui.letters === d.letters}">
                <strong>${d.label}</strong><span>${d.letters} letters</span>
              </button>`).join('')}
          </div>
        </section>
        <button class="primary ${r()}" id="play">
          ${viewResult() ? `${icon('check', 20, 2.6)} View Result` : `${icon('play', 18)} Play`}
        </button>
        <a class="outline ${r()}" href="${APP_STORE}">${icon('people', 18, 1.6)} Race friends on iPhone</a>
        <section class="card ${r()}" aria-labelledby="stats-caption">
          <h2 class="caption" id="stats-caption">Stats</h2>
          <div class="stats">
            ${[[game.stats.puzzlesSolved, 'Solved'], [game.stats.optimalSolves, 'Optimal'], [game.stats.bestStreak, 'Best Streak'], [game.stats.totalScore, 'Score']]
              .map(([v, l]) => `<div class="stat"><strong>${v}</strong><span>${l}</span></div>`).join('')}
          </div>
        </section>
      </div>
    </main>`);

  app.querySelectorAll('[data-mode]').forEach((b) => b.addEventListener('click', () => {
    ui.mode = b.dataset.mode;
    updateMenuSelection();
  }));
  app.querySelectorAll('[data-letters]').forEach((b) => b.addEventListener('click', () => {
    ui.letters = Number(b.dataset.letters);
    renderMenuQuietly();
  }));
  app.querySelector('#play').addEventListener('click', () => {
    const date = new Date();
    const saved = ui.mode === 'dailyChallenge' ? game.dailyResult(ui.letters, date) : null;
    if (saved) navigate(() => renderResults(saved, { celebrate: false }));
    else if (game.start(ui.mode, ui.letters, date)) navigate(renderGame);
  });
  setUpMenuPopover();

  function updateMenuSelection() {
    app.querySelectorAll('[data-mode]').forEach((b) => b.setAttribute('aria-pressed', b.dataset.mode === ui.mode));
    app.querySelector('#play').innerHTML = viewResult() ? `${icon('check', 20, 2.6)} View Result` : `${icon('play', 18)} Play`;
  }
}

/// Re-render after a difficulty change, without replaying the entrance.
function renderMenuQuietly() {
  const focused = document.activeElement?.dataset?.letters;
  renderMenu();
  app.querySelectorAll('.rise').forEach((el) => el.classList.remove('rise'));
  if (focused) app.querySelector(`[data-letters="${focused}"]`)?.focus();
}

function setUpMenuPopover() {
  const open = app.querySelector('#menu-open');
  const pages = [['About', 'info', renderAbout], ['Settings', 'sliders', renderSettings], ['Help', 'question', renderHelp]];
  let popover = null;
  const close = () => {
    popover?.remove();
    popover = null;
    open.setAttribute('aria-expanded', 'false');
    document.removeEventListener('pointerdown', outside, true);
    document.removeEventListener('keydown', escape);
  };
  const outside = (e) => { if (!popover?.contains(e.target) && !open.contains(e.target)) close(); };
  const escape = (e) => { if (e.key === 'Escape') { close(); open.focus(); } };
  open.addEventListener('click', () => {
    if (popover) return close();
    popover = document.createElement('div');
    popover.className = 'menu-popover';
    popover.setAttribute('role', 'menu');
    popover.innerHTML = pages.map(([name, i]) => `<button role="menuitem" data-page="${name}">${name}${icon(i)}</button>`).join('');
    open.parentElement.append(popover);
    open.setAttribute('aria-expanded', 'true');
    popover.querySelectorAll('button').forEach((b, i) => b.addEventListener('click', () => {
      close();
      navigate(pages[i][2]);
    }));
    popover.querySelector('button').focus();
    document.addEventListener('pointerdown', outside, true);
    document.addEventListener('keydown', escape);
  });
  cleanup = close;
}

function page(title, body) {
  show(`
    <div class="screen">
      <nav class="page-bar">
        <button class="icon-button" id="page-back" aria-label="Back to menu">${icon('back', 22, 2.6)}</button>
        <h1>${title}</h1><span></span>
      </nav>
      <main class="column">${body}</main>
    </div>`);
  app.querySelector('#page-back').addEventListener('click', toMenu);
}

function renderHelp() {
  const words = ['CAT', 'COT', 'DOT', 'DOG'];
  const control = (title, i, text) =>
    `<div class="control">${icon(i)}<div><strong>${title}</strong><p class="body secondary">${text}</p></div></div>`;
  page('Help', `
    <section class="card" style="display:grid;gap:12px">
      <h2 class="headline">How to play</h2>
      <p class="body secondary">Reach the target by changing exactly one letter at a time. Every step must be a real word of the same length that you haven’t used in this chain.</p>
      <div class="example" role="img" aria-label="Example chain: cat, cot, dot, dog.">
        ${words.map((w, i) => `${i ? icon('arrowRight', 16) : ''}<span>${w}</span>`).join('')}
      </div>
    </section>
    <section class="card" style="display:grid;gap:16px">
      <h2 class="headline">Controls</h2>
      ${control('Submit', 'arrowUp', 'Type the next word, then tap Submit or press Return.')}
      ${control('Undo', 'undo', 'Take back your last word and try a different route.')}
      ${control('Hint', 'bulb', 'In Quick Play, fill in a suggested next word. Submit it when you’re ready.')}
      ${control('Skip', 'skip', `In Time Attack, pass over a puzzle for the next one. It costs ${SKIP_PENALTY} points, even below zero, and a sprint has two.`)}
    </section>`);
}

function renderAbout() {
  page('About', `
    <section class="card" style="display:grid;gap:16px">
      <div style="display:grid;gap:8px">
        <h2 class="title">Word Chains</h2>
        <p class="secondary" style="font-size:13px;font-weight:500">Web version</p>
      </div>
      <p class="body secondary">Play a quick puzzle, solve the Daily Challenge, or race the clock in Time Attack. To race friends online, get <a href="${APP_STORE}">Word Chains for iPhone</a>.</p>
      <p class="body secondary">Puzzle words come from SCOWL (<a href="/play/SCOWL_COPYRIGHT.txt">copyright notice</a>), and definitions from WordNet (<a href="/play/WORDNET_LICENSE.txt">WordNet license</a>). Your stats stay in this browser.</p>
      <p class="body"><a href="/">wordchains.uk</a></p>
    </section>`);
}

function renderSettings() {
  const row = (key, label, footer, { checked, disabled = false }) => `
    <div>
      <div class="setting"><label>${label}<input type="checkbox" role="switch" class="switch" data-setting="${key}" ${checked ? 'checked' : ''} ${disabled ? 'disabled' : ''}></label></div>
      <p class="secondary" style="padding:6px 16px 0;font-size:13px">${footer}</p>
    </div>`;
  page('Settings', `
    <div class="settings">
      ${row('sound', 'Sound Effects', 'Plays short sounds for words and solves.', { checked: setting('sound', true) })}
      ${canVibrate ? row('haptics', 'Haptics', 'Feel feedback for incorrect words and solves.', { checked: setting('haptics', true) }) : ''}
      ${row('reduceMotion', 'Reduce Motion', systemReduceMotion.matches
        ? 'Reduce Motion is on in your device’s accessibility settings.'
        : 'Reduces game animations such as shaking and celebrations.',
        { checked: reduceMotion(), disabled: systemReduceMotion.matches })}
    </div>`);
  app.querySelectorAll('[data-setting]').forEach((input) => input.addEventListener('change', () => {
    storage.setItem(SETTINGS[input.dataset.setting], String(input.checked));
    applyMotion();
  }));
}

// MARK: - Game

function renderGame() {
  const letters = game.letters;
  show(`
    <main class="game letters-${letters}">
      <header class="puzzle-header">
        <div class="heading">
          <button class="back" id="game-back" aria-label="Back to menu">${icon('back', 18, 2.6)}</button>
          <h1 class="mode-label">${modeLabel(game.mode)}</h1>
          <span class="pill d${letters}">${difficultyLabel(letters)}</span>
        </div>
        <div class="details">
          <div class="ends"><span class="start"></span>${icon('arrowRight', 14, 3)}<span class="target"></span></div>
          <div class="steps" aria-live="off"><strong>0</strong><span>Steps</span></div>
        </div>
      </header>
      <div class="chain-area"><div class="chain" role="list" aria-label="Chain"></div></div>
      ${game.mode === 'timeAttack' ? `
        <div class="time-bar" role="timer" aria-label="">
          <div class="clock">${icon('timer', 16)}<span></span></div>
          <div>${icon('checkOutline', 16)}<span class="solved"></span></div>
          <div>${icon('flame', 16)}<span class="points"></span></div>
        </div>` : ''}
      <form class="word-editor" autocomplete="off">
        <div class="feedback-slot" aria-live="polite"></div>
        <div class="input-row">
          <button type="button" class="control-button undo" aria-label="Undo"><span>${icon('undo', 18, 2.4)}</span></button>
          <input class="word-input" name="word" placeholder="Enter a word..." aria-label="Next word"
            autocapitalize="none" autocorrect="off" spellcheck="false" enterkeyhint="go" inputmode="text">
          <button type="submit" class="control-button submit" aria-label="Submit"><span>${icon('arrowUp', 18, 2.6)}</span></button>
          ${game.hintsAllowed ? `<button type="button" class="control-button hint" aria-label="Hint"><span>${icon('bulb', 18)}</span></button>` : ''}
          ${game.mode === 'timeAttack' ? `<button type="button" class="control-button skip" aria-label="Skip, costs ${SKIP_PENALTY} points"><span>${icon('skip', 18)}</span></button>` : ''}
        </div>
      </form>
    </main>`);
  document.documentElement.classList.add('in-game');

  const $ = (s) => app.querySelector(s);
  const form = $('.word-editor');
  const input = $('.word-input');
  const chainEl = $('.chain');
  let renderedChain = [];
  let resultsTimer;

  // Buttons keep the keyboard up: they act without taking focus from the field.
  form.querySelectorAll('button').forEach((b) => b.addEventListener('pointerdown', (e) => e.preventDefault()));
  // iOS Safari closes the keyboard on a form's implicit submit, so Return
  // submits here instead.
  input.addEventListener('keydown', (e) => {
    if (e.key !== 'Enter' || e.isComposing) return;
    e.preventDefault();
    form.requestSubmit();
  });

  function update({ arrived = false } = {}) {
    const p = game.puzzle;
    $('.ends .start').textContent = p.start.toUpperCase();
    $('.ends .target').textContent = p.target.toUpperCase();
    $('.steps strong').textContent = game.stepsTaken;
    $('.steps').setAttribute('aria-label', `${game.stepsTaken} steps`);
    drawChain(arrived);
    $('.chain-area .solved-pill')?.remove();
    if (game.mode === 'timeAttack' && game.isComplete && !game.summary) {
      $('.chain-area').insertAdjacentHTML('beforeend', `<div class="solved-pill" aria-hidden="true">Solved! +${game.score}</div>`);
    }
    updateControls();
  }

  /// The feedback, field and buttons: all a keystroke changes.
  function updateControls() {
    const message = game.feedback;
    const slot = $('.feedback-slot');
    slot.innerHTML = message && game.lastResult !== 'timeUp'
      ? `<div class="feedback${game.lastResult === 'skipped' ? ' notice' : ''}">${icon(FEEDBACK_ICONS[game.lastResult] ?? 'warn', 14, 2.4)}<span>${message}</span></div>` : '';
    input.classList.toggle('refused', REFUSALS.has(game.lastResult));
    input.classList.toggle('valid', game.lastResult === 'valid');
    $('.undo').disabled = !game.canUndo;
    if ($('.skip')) $('.skip').disabled = !game.canSkip;
    $('.submit').disabled = !input.value.trim();
    form.hidden = game.isComplete && game.mode !== 'timeAttack';
    updateBar();
  }

  function drawChain(arrived) {
    const chain = game.chain;
    const target = game.puzzle.target;
    const same = renderedChain.length && renderedChain[0] === chain[0];
    const grew = same && chain.length === renderedChain.length + 1;
    renderedChain = [...chain];
    const done = chain.includes(target);
    const rung = (word, i) => {
      const prev = chain[i - 1];
      const classes = ['rung', i === 0 && 'start', i === chain.length - 1 && !done && 'latest', grew && arrived && i === chain.length - 1 && 'new']
        .filter(Boolean).join(' ');
      return `${i ? '<div class="connector" aria-hidden="true"><i></i><i></i><i></i></div>' : ''}
        <div class="${classes}" role="listitem" aria-label="${word.toUpperCase()}">${[...word].map((c, k) =>
          `<span class="tile${prev && prev[k] !== c ? ' changed' : ''}" aria-hidden="true">${c.toUpperCase()}</span>`).join('')}</div>`;
    };
    chainEl.innerHTML = chain.map(rung).join('') + (done ? '' : `
      <div class="connector pending" aria-hidden="true"><i></i><i></i><i></i></div>
      <div class="rung target" role="listitem" aria-label="Target: ${target.toUpperCase()}">${[...target].map((c) =>
        `<span class="tile" aria-hidden="true">${c.toUpperCase()}</span>`).join('')}</div>`);
    chainEl.scrollTo({ top: chainEl.scrollHeight, behavior: reduceMotion() ? 'auto' : 'smooth' });
  }

  function updateBar() {
    if (game.mode !== 'timeAttack') return;
    const secs = game.secondsLeft;
    const clock = $('.clock');
    clock.classList.toggle('warn', secs <= 30 && secs > 10);
    clock.classList.toggle('urgent', secs <= 10);
    clock.querySelector('span').textContent = `${secs}s`;
    $('.solved').textContent = game.sprint.solved;
    $('.points').textContent = game.sprint.score;
    $('.time-bar').setAttribute('aria-label', `${secs} seconds left, ${game.sprint.solved} solved, ${game.sprint.score} points`);
  }

  function react(result) {
    const cue = cueFor(result);
    if (cue) play(cue, game.stepsTaken);
    if (REFUSALS.has(result) && !reduceMotion()) {
      input.classList.remove('shake');
      void input.offsetWidth;
      input.classList.add('shake');
    }
    if (game.feedback && result !== 'timeUp') announce(game.feedback);
  }

  form.addEventListener('submit', (e) => {
    e.preventDefault();
    input.focus({ preventScroll: true });
    const word = input.value;
    if (!word.trim()) return;
    const result = game.submit(word);
    if (result === 'timeUp') return showSummary();
    input.value = '';
    react(result);
    update({ arrived: true });
    if (result === 'reachedTarget') {
      if (game.mode === 'timeAttack') announce(`Solved, plus ${game.score} points`);
      else resultsTimer = setTimeout(() => renderResults(game.result, { streak: game.streak }), 500);
    }
  });

  input.addEventListener('input', () => {
    if (game.lastResult && game.lastResult !== 'timeUp') game.lastResult = null;
    input.classList.remove('shake');
    updateControls();
  });

  $('.undo').addEventListener('click', () => {
    if (!game.undo()) return;
    input.value = '';
    play('takeback', game.stepsTaken);
    update();
  });

  $('.hint')?.addEventListener('click', () => {
    const next = game.hint();
    if (next) input.value = next;
    else announce(game.feedback);
    update();
    input.focus();
  });

  $('.skip')?.addEventListener('click', () => {
    const before = game.feedback;
    if (!game.skip()) {
      if (game.summary) showSummary();
      return;
    }
    input.value = '';
    update();
    // A second skip in a row leaves the message as it was, unannounced.
    if (game.feedback === before) announce(before);
    else announce(game.feedback);
    input.focus({ preventScroll: true });
  });

  $('#game-back').addEventListener('click', toMenu);

  let ticker;
  if (game.mode === 'timeAttack') {
    // One clock for the sprint; a sprint left mid-way stops here, unrecorded.
    ticker = setInterval(() => {
      const wasComplete = game.isComplete;
      game.tick();
      if (game.summary) return showSummary();
      if (wasComplete && !game.isComplete) {
        update();
      } else {
        updateBar();
      }
    }, 200);
  }

  function showSummary() {
    clearInterval(ticker);
    renderSummary();
  }

  cleanup = () => {
    clearInterval(ticker);
    clearTimeout(resultsTimer);
  };

  update();
  input.focus({ preventScroll: true });
}

// MARK: - Results

function renderResults(result, { streak = 0, celebrate = true } = {}) {
  const steps = Math.max(0, result.chain.length - 1);
  const optimal = steps === result.optimalSteps;
  const close = steps <= result.optimalSteps + 1;
  const [emoji, title] = optimal ? ['🌟', 'Optimal!'] : close ? ['🎉', 'Great Job!'] : ['✅', 'Complete!'];
  const text = shareText(result);
  const best = bestPath(result, game.graph);
  loadDefinitions();
  let rise = 0;
  const r = () => (celebrate ? `rise" style="--i:${rise++}` : '');
  show(`
    <main class="screen">
      <div class="column">
        <header class="result-header ${r()}">
          <div class="emoji" aria-hidden="true" ${celebrate ? '' : 'style="animation:none"'}>${emoji}</div>
          <h1 class="big-title">${title}</h1>
          <p class="body secondary">${result.chain[0]} → ${result.chain.at(-1)}</p>
          ${result.daily ? `<p class="secondary" style="font-size:13px;font-weight:500">Daily Challenge · ${difficultyLabel(result.daily.letters)} · ${result.daily.day}</p>` : ''}
        </header>
        <section class="card score-card ${r()}">
          <div class="score-row">
            <div>${icon('walk', 18)}<strong>${steps}</strong><span>Steps</span></div>
            <div>${icon('star', 18)}<strong>${result.optimalSteps}</strong><span>Optimal</span></div>
            <div>${icon('flame', 18)}<strong>+${result.score}</strong><span>Points</span></div>
          </div>
          ${streak > 1 ? `<div class="streak">${icon('bolt', 16)}${streak} streak!</div>` : ''}
        </section>
        <section class="card ${r()}">
          <h2 class="caption">Your Chain</h2>
          ${chainWords(result.chain)}
        </section>
        ${best ? `<div class="best-path-slot ${r()}"><button class="bordered" id="best-path-show">${icon('star', 18)} Show Best Path</button></div>` : ''}
        <div class="actions ${r()}">
          ${text ? `<button class="primary" id="share">${icon('share', 20)} <span>Share Result</span></button>`
            : `<button class="primary" id="again">${icon('refresh', 20, 2.4)} New Puzzle</button>`}
          <button class="bordered" id="menu">Back to Menu</button>
        </div>
      </div>
      ${celebrate && !reduceMotion() ? confetti() : ''}
    </main>`);
  app.querySelector('#menu').addEventListener('click', toMenu);
  app.querySelector('#best-path-show')?.addEventListener('click', (e) => {
    const slot = e.currentTarget.parentElement;
    slot.innerHTML = `<section class="card best-path" aria-labelledby="best-path-caption" tabindex="-1">
      <h2 class="caption" id="best-path-caption">Best Path</h2>${chainWords(best)}</section>`;
    slot.firstElementChild.focus({ preventScroll: true });
    slot.firstElementChild.scrollIntoView({ block: 'nearest', behavior: reduceMotion() ? 'auto' : 'smooth' });
    announce(`Best path: ${best.join(', ')}`);
  });
  setUpDefinitions(app);
  app.querySelector('#again')?.addEventListener('click', () => {
    if (game.start(game.mode, game.letters)) renderGame();
  });
  app.querySelector('#share')?.addEventListener('click', async (e) => {
    const label = e.currentTarget.querySelector('span');
    try {
      if (navigator.share && matchMedia('(pointer: coarse)').matches) {
        await navigator.share({ title: shareTitle(result), text });
        return;
      }
      await navigator.clipboard.writeText(text);
      label.textContent = 'Copied';
      announce('Result copied');
      setTimeout(() => (label.textContent = 'Share Result'), 2000);
    } catch {
      // Cancelled.
    }
  });
  if (celebrate) announce(`${title} ${steps} steps, ${result.score} points.`);
}

function confetti() {
  const colors = ['var(--accent)', 'var(--gradient-end)', 'var(--chain-start)', 'var(--warning)', 'var(--hint)', '#ff2d55', '#ffcc00'];
  const dots = Array.from({ length: 40 }, () => {
    const s = 4 + Math.random() * 6;
    return `<i style="--x:${10 + Math.random() * 80}%;--to:${Math.random() * 100}%;--s:${s}px;--c:${colors[Math.floor(Math.random() * colors.length)]};animation-delay:${300 + Math.random() * 150}ms"></i>`;
  });
  return `<div class="confetti" aria-hidden="true">${dots.join('')}</div>`;
}

function renderSummary() {
  const s = game.summary;
  const letters = game.letters;
  show(`
    <main class="screen">
      <div class="column">
        <header class="result-header rise">
          <div style="color:${s.isNewBest ? 'var(--warning)' : 'var(--accent)'}">${icon(s.isNewBest ? 'trophy' : 'timer', 56, 1.8)}</div>
          <h1 class="big-title">Time's up</h1>
          <p class="body secondary">${difficultyLabel(letters)} · ${TIME_ATTACK_SECONDS[letters]} seconds</p>
        </header>
        <section class="card score-card rise" style="--i:1">
          <div class="score-row summary-row">
            <div><strong>${s.solved}</strong><span>Solved</span></div>
            <div><strong>${s.score}</strong><span>Points</span></div>
            <div><strong>${s.best}</strong><span>Best</span></div>
          </div>
          ${s.isNewBest ? '<div class="streak">New personal best!</div>' : ''}
        </section>
        <div class="actions rise" style="--i:2">
          <button class="primary" id="replay">${icon('refresh', 20, 2.4)} Beat your best</button>
          <button class="bordered" id="menu">Back to Menu</button>
        </div>
      </div>
    </main>`);
  announce(`Time's up. ${s.solved} solved, ${s.score} points${s.isNewBest ? '. New personal best.' : `, best ${s.best}.`}`);
  if (canVibrate && setting('haptics', true)) navigator.vibrate(s.isNewBest ? [10, 30, 25] : [30, 50, 30]);
  app.querySelector('#menu').addEventListener('click', toMenu);
  app.querySelector('#replay').addEventListener('click', () => {
    if (game.start('timeAttack', letters)) renderGame();
  });
}

// MARK: - Definitions

/// A finished chain, each word a button that shows what it means.
const chainWords = (words) => `<p class="chain-words">${words.map((w, i) =>
  `<span class="chain-link"><button type="button" class="chain-word" data-word="${w}" aria-haspopup="dialog" title="Show what ${w} means">${w}</button>${i < words.length - 1 ? '<span class="arrow" aria-hidden="true">→</span>' : ''}</span>`).join('')}</p>`;

let definitions = null;
/// Fetched when a finished chain first shows, not at launch.
function loadDefinitions() {
  definitions ??= fetch('/play/definitions.json')
    .then((r) => (r.ok ? r.text() : Promise.reject(new Error(String(r.status)))))
    .then(parseDefinitions)
    .catch(() => {
      definitions = null;
      return {};
    });
  return definitions;
}

let closeDefinition = () => {};

function setUpDefinitions(root) {
  root.querySelectorAll('.chain-words').forEach((list) => list.addEventListener('click', async (e) => {
    const button = e.target.closest('.chain-word');
    if (!button) return;
    const word = button.dataset.word;
    const card = definitionCard(word, await loadDefinitions());
    showDefinition(button, card);
  }));
}

/// Above the word, inside the screen's edges; below it when there is no room above.
function showDefinition(anchor, card) {
  closeDefinition();
  const el = document.createElement('div');
  el.className = 'definition';
  el.setAttribute('role', 'dialog');
  el.setAttribute('aria-label', `Definition of ${card.word}`);
  el.tabIndex = -1;
  el.innerHTML = `<strong class="definition-word"></strong>${card.note ? '<em class="definition-note"></em>' : ''}<p class="definition-text${card.known ? '' : ' secondary'}"></p>`;
  el.querySelector('.definition-word').textContent = card.word;
  if (card.note) el.querySelector('.definition-note').textContent = card.note;
  el.querySelector('.definition-text').textContent = card.text;
  document.body.append(el);
  const place = () => {
    const a = anchor.getBoundingClientRect();
    const margin = 8;
    const width = el.offsetWidth;
    const left = Math.min(Math.max(margin, a.left + a.width / 2 - width / 2), innerWidth - width - margin);
    const above = a.top - el.offsetHeight - margin;
    el.style.left = `${left}px`;
    el.style.top = `${above >= margin ? above : a.bottom + margin}px`;
  };
  place();
  const outside = (e) => { if (!el.contains(e.target) && e.target !== anchor) closeDefinition(); };
  const key = (e) => { if (e.key === 'Escape') { closeDefinition(); anchor.focus(); } };
  document.addEventListener('pointerdown', outside, true);
  document.addEventListener('keydown', key);
  addEventListener('scroll', closeDefinition, { once: true, capture: true });
  addEventListener('resize', place);
  closeDefinition = () => {
    el.remove();
    document.removeEventListener('pointerdown', outside, true);
    document.removeEventListener('keydown', key);
    removeEventListener('scroll', closeDefinition, { capture: true });
    removeEventListener('resize', place);
    closeDefinition = () => {};
  };
  announce(`${card.word}${card.note ? `, ${card.note}` : ''}: ${card.text}`);
}

// MARK: - Loading

function drawFractal(canvas) {
  const ctx = canvas.getContext('2d');
  const color = getComputedStyle(document.documentElement).getPropertyValue('--accent').trim();
  const edge = (a, b, depth, levels) => {
    if (!levels) return ctx.lineTo(b[0], b[1]);
    const dx = b[0] - a[0];
    const dy = b[1] - a[1];
    const first = [a[0] + dx / 3, a[1] + dy / 3];
    const last = [b[0] - dx / 3, b[1] - dy / 3];
    const h = (depth * Math.sqrt(3)) / 6;
    const peak = [a[0] + dx / 2 + dy * h, a[1] + dy / 2 - dx * h];
    for (const [p, q] of [[a, first], [first, peak], [peak, last], [last, b]]) edge(p, q, depth, levels - 1);
  };
  let frame;
  const draw = (t) => {
    const depth = reduceMotion() ? 0.65 : 0.65 + 0.35 * Math.sin((t / 1000) * ((2 * Math.PI) / 6));
    const { width: w, height: hgt } = canvas;
    const r = Math.min(w, hgt) * 0.43;
    const c = [w / 2, hgt / 2];
    const side = (r * Math.sqrt(3)) / 2;
    const top = [c[0], c[1] - r];
    const right = [c[0] + side, c[1] + r / 2];
    const left = [c[0] - side, right[1]];
    ctx.clearRect(0, 0, w, hgt);
    ctx.beginPath();
    ctx.moveTo(...top);
    for (const [a, b] of [[top, right], [right, left], [left, top]]) edge(a, b, depth, 2);
    ctx.closePath();
    ctx.strokeStyle = color;
    ctx.lineWidth = 3;
    ctx.lineJoin = 'round';
    ctx.stroke();
    frame = requestAnimationFrame(draw);
  };
  frame = requestAnimationFrame(draw);
  return () => cancelAnimationFrame(frame);
}

// The visual viewport, so the input row sits above an on-screen keyboard.
function trackViewport() {
  const vv = window.visualViewport;
  if (!vv) return;
  const set = () => {
    document.documentElement.style.setProperty('--vvh', `${vv.height}px`);
    document.documentElement.style.setProperty('--vvtop', `${vv.offsetTop}px`);
  };
  vv.addEventListener('resize', set);
  vv.addEventListener('scroll', set);
  set();
}

async function main() {
  const stop = drawFractal(document.querySelector('.fractal'));
  trackViewport();
  try {
    const [words, common] = await Promise.all(['/play/words.txt', '/play/common_words.txt'].map(async (url) => {
      const response = await fetch(url);
      if (!response.ok) throw new Error(`${url}: ${response.status}`);
      return response.text();
    }));
    const generator = new PuzzleGenerator(new WordGraph(parseWords(words)), new Set(parseWords(common)));
    game = new Game({ storage, generator });
    stop();
    history.replaceState({ screen: 'menu' }, '');
    renderMenu();
  } catch {
    stop();
    show(`
      <main class="loading" style="text-align:center;padding:20px">
        <div style="display:grid;gap:16px;justify-items:center">
          <div style="color:var(--warning)">${icon('warn', 48, 1.8)}</div>
          <h1 class="headline">Could not load the words</h1>
          <p class="body secondary">Check your connection and try again.</p>
          <button class="bordered" id="retry">Retry</button>
        </div>
      </main>`);
    app.querySelector('#retry').addEventListener('click', () => location.reload());
  }
}

main();
