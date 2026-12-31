// wordchains.uk/play in Chromium, at phone and desktop sizes.
import assert from 'node:assert/strict';
import { readFile, readFileSync } from 'node:fs';
import { createServer } from 'node:http';
import { extname, join, normalize } from 'node:path';
import { after, before, test } from 'node:test';
import { fileURLToPath } from 'node:url';
import { chromium, devices } from 'playwright';
import { WordGraph, parseWords } from '../public/play/game.js';

const root = fileURLToPath(new URL('../public/', import.meta.url));
const types = { '.html': 'text/html', '.js': 'text/javascript', '.css': 'text/css', '.txt': 'text/plain', '.png': 'image/png', '.json': 'application/json' };
const graph = new WordGraph(parseWords(readFileSync(join(root, 'play/words.txt'), 'utf8')));
const definitions = JSON.parse(readFileSync(join(root, 'play/definitions.json'), 'utf8'));

/// A chain longer than the shortest: leaves the shortest chain at the first
/// word with a way round that rejoins it nowhere earlier.
function detour(start, target) {
  const shortest = graph.shortestPath(start, target);
  const on = new Set(shortest);
  for (let i = 0; i < shortest.length - 1; i++) {
    const prefix = shortest.slice(0, i + 1);
    for (const n of graph.edges[graph.index.get(shortest[i])].map((k) => graph.nodes[k])) {
      if (on.has(n)) continue;
      const rest = graph.shortestPath(n, target, prefix);
      if (rest && prefix.length + rest.length > shortest.length) return [...prefix, ...rest];
    }
  }
  throw new Error(`no detour from ${start} to ${target}`);
}

let server;
let browser;
let base;

before(async () => {
  // Like the Worker's assets: /play/ serves play/index.html.
  server = createServer((req, res) => {
    let path = normalize(decodeURIComponent(new URL(req.url, 'http://x').pathname));
    if (path === '/play') return res.writeHead(307, { location: '/play/' }).end();
    if (path.endsWith('/')) path += 'index.html';
    readFile(join(root, path), (err, body) => {
      if (err) return res.writeHead(404).end();
      res.writeHead(200, { 'content-type': types[extname(path)] ?? 'application/octet-stream' }).end(body);
    });
  });
  await new Promise((resolve) => server.listen(0, resolve));
  base = `http://localhost:${server.address().port}`;
  browser = await chromium.launch();
});

after(async () => {
  await browser?.close();
  server?.close();
});

const SCOWL_TYPE = 'text/plain';

const SIZES = { phone: devices['iPhone 13'], desktop: { viewport: { width: 1280, height: 800 } } };

async function open(size, t, { at } = {}) {
  const context = await browser.newContext(SIZES[size]);
  if (at) await context.clock.setFixedTime(at);
  t.after(() => context.close());
  const page = await context.newPage();
  const errors = [];
  page.on('pageerror', (e) => errors.push(e.message));
  t.after(() => assert.deepEqual(errors, []));
  await page.goto(`${base}/play`);
  await page.locator('#play').waitFor();
  return page;
}

// Nothing reaches past the right edge, clipped or not.
const noSideScroll = (page) =>
  page.evaluate(() => [...document.querySelectorAll('#app *')].every((el) => el.getBoundingClientRect().right <= innerWidth));

// What a tap at the element's center lands on: the element, not one drawn over it.
const onTop = (locator) =>
  locator.evaluate((el) => {
    const r = el.getBoundingClientRect();
    return el.contains(document.elementFromPoint(r.x + r.width / 2, r.y + r.height / 2));
  });

async function solve(page) {
  const [start, target] = await page.locator('.ends span').allTextContents();
  for (const word of graph.shortestPath(start.toLowerCase(), target.toLowerCase()).slice(1)) {
    await page.locator('.word-input').fill(word);
    await page.keyboard.press('Enter');
  }
}

for (const size of Object.keys(SIZES)) {
  test(`${size}: a quick play puzzle solves with hints and Return`, async (t) => {
    const page = await open(size, t);
    await page.click('[data-letters="3"]');
    await page.click('#play');
    const input = page.locator('.word-input');
    await assert.doesNotReject(input.waitFor());
    assert.ok(await input.evaluate((el) => el === document.activeElement), 'the field takes focus');
    assert.ok(await noSideScroll(page), 'the game fits the width');

    await input.fill('zz');
    await page.keyboard.press('Enter');
    assert.equal(await page.locator('.feedback').textContent(), 'Must be 3 letters');
    assert.equal(await input.inputValue(), '', 'a refused word clears, as on iOS');

    const firstRung = await page.locator('.rung').first().elementHandle();
    await input.fill('ab');
    assert.ok(await firstRung.evaluate((el) => el.isConnected), 'typing leaves the chain alone');
    await input.fill('');

    for (let i = 0; i < 10 && await page.locator('.word-editor').isVisible(); i++) {
      await page.click('.hint');
      await page.keyboard.press('Enter');
    }
    assert.equal(await page.locator('.big-title').count(), 0, 'the solved chain shows before the results');
    assert.ok(await page.locator('.word-editor').isHidden(), 'the input goes once the puzzle is solved');
    await page.locator('.big-title').waitFor();
    assert.equal(await page.locator('.big-title').textContent(), 'Optimal!');
    assert.ok(await noSideScroll(page));

    await page.click('#menu');
    await page.locator('#play').waitFor();
    assert.equal(await page.locator('.stat strong').first().textContent(), '1');
  });

  test(`${size}: the menu opens over the cards and leads to every page`, async (t) => {
    const page = await open(size, t);
    assert.ok(await noSideScroll(page));
    for (const name of ['About', 'Settings', 'Help']) {
      await page.click('#menu-open');
      const item = page.locator(`[data-page=${name}]`);
      assert.ok(await onTop(item), `${name} is drawn over the cards`);
      await item.click();
      assert.equal(await page.locator('.page-bar h1').textContent(), name);
      await page.goBack();
      await page.locator('#play').waitFor();
    }
  });
}

for (const size of Object.keys(SIZES)) {
  test(`${size}: the chain starts at the top of the board, as on iOS`, async (t) => {
    const page = await open(size, t);
    await page.click('#play');
    await page.locator('.word-input').waitFor();
    const gap = await page.locator('.chain').evaluate((chain) =>
      chain.firstElementChild.getBoundingClientRect().top - chain.getBoundingClientRect().top);
    assert.ok(gap <= 24, `first rung ${gap}px below the board's top`);
  });
}

test('the daily challenge has no hint, and once solved shows its result instead of replaying', async (t) => {
  const page = await open('phone', t, { at: new Date('2026-12-04T12:00:00') });
  await page.click('[data-mode=dailyChallenge]');
  await page.click('#play');
  await page.locator('.word-input').waitFor();
  assert.equal(await page.locator('.hint').count(), 0);
  await solve(page);
  await page.locator('#share').waitFor();
  await page.click('#menu');
  await page.click('[data-mode=dailyChallenge]');
  assert.match(await page.locator('#play').textContent(), /View Result/);
  assert.equal(await page.locator('[data-mode=dailyChallenge] .solved-badge').count(), 1);
  await page.click('#play');
  assert.equal(await page.locator('.big-title').textContent(), 'Optimal!');
});

test('time attack deals the next puzzle after a solve', async (t) => {
  const page = await open('phone', t);
  await page.click('[data-mode=timeAttack]');
  await page.click('[data-letters="3"]');
  await page.click('#play');
  await page.locator('.time-bar').waitFor();
  assert.equal(await page.locator('.hint').count(), 0);
  await solve(page);
  assert.equal(await page.locator('.solved').textContent(), '1');
  // Typing on through the celebration carries into the next puzzle.
  await page.locator('.word-input').fill('ab');
  await page.locator('.solved-pill').waitFor({ state: 'detached' });
  assert.equal(await page.locator('.rung:not(.target)').count(), 1);
  assert.equal(await page.locator('.word-input').inputValue(), 'ab');
});

test('time attack skips a puzzle for 50 points, twice a sprint', async (t) => {
  const page = await open('phone', t);
  await page.click('[data-mode=timeAttack]');
  await page.click('[data-letters="3"]');
  await page.click('#play');
  await page.locator('.time-bar').waitFor();
  const first = await page.locator('.ends').textContent();
  await page.click('.skip');
  assert.equal(await page.locator('.feedback').textContent(), 'Skipped, −50 points. 1 skip left');
  assert.notEqual(await page.locator('.ends').textContent(), first, 'a new puzzle');
  assert.equal(await page.locator('.points').textContent(), '-50');
  assert.equal(await page.locator('.rung:not(.target)').count(), 1);
  await page.click('.skip');
  assert.equal(await page.locator('.feedback').textContent(), 'Skipped, −50 points. No skips left');
  assert.ok(await page.locator('.skip').isDisabled());
});

test('quick play and the daily offer no skip', async (t) => {
  const page = await open('phone', t);
  await page.click('#play');
  await page.locator('.word-input').waitFor();
  assert.equal(await page.locator('.skip').count(), 0);
  await page.click('#game-back');
  await page.click('[data-mode=dailyChallenge]');
  await page.click('#play');
  await page.locator('.word-input').waitFor();
  assert.equal(await page.locator('.skip').count(), 0);
});

test('a daily solved the long way shows the best path, also from the saved result', async (t) => {
  const page = await open('phone', t, { at: new Date('2026-12-04T12:00:00') });
  await page.click('[data-mode=dailyChallenge]');
  await page.click('[data-letters="5"]');
  await page.click('#play');
  await page.locator('.word-input').waitFor();
  const [start, target] = (await page.locator('.ends span').allTextContents()).map((w) => w.toLowerCase());
  for (const word of detour(start, target).slice(1)) {
    await page.locator('.word-input').fill(word);
    await page.keyboard.press('Enter');
  }
  const shortest = graph.shortestPath(start, target);
  const reveal = async () => {
    await page.locator('#best-path-show').waitFor();
    assert.equal(await page.locator('.best-path').count(), 0, 'hidden until asked');
    const [button, star] = await Promise.all(['#best-path-show', '#best-path-show svg'].map((q) => page.locator(q).boundingBox()));
    assert.ok(star.y > button.y && star.y + star.height < button.y + button.height / 2 + star.height, 'the star sits beside the label');
    assert.ok(button.height <= 50, `one line, not ${button.height}px`);
    await page.click('#best-path-show');
    assert.deepEqual(await page.locator('.best-path .chain-word').allTextContents(), shortest);
    await page.locator('.best-path .chain-word').nth(1).click();
    await page.locator('.definition-text').waitFor({ timeout: 2000 });
    await page.keyboard.press('Escape');
  };
  await reveal();
  await page.click('#menu');
  await page.click('[data-mode=dailyChallenge]');
  await page.click('#play');
  await reveal();
});

test('an optimal daily offers no best path', async (t) => {
  const page = await open('phone', t, { at: new Date('2026-12-04T12:00:00') });
  await page.click('[data-mode=dailyChallenge]');
  await page.click('#play');
  await page.locator('.word-input').waitFor();
  await solve(page);
  await page.locator('#share').waitFor();
  assert.equal(await page.locator('#best-path-show').count(), 0);
});

for (const size of Object.keys(SIZES)) {
  test(`${size}: tapping a finished chain's word shows what it means, on screen`, async (t) => {
    // A fixed day deals a fixed daily: bra to cab, which fills a phone's row.
    const page = await open(size, t, { at: new Date('2026-12-07T12:00:00') });
    await page.click('[data-mode=dailyChallenge]');
    await page.click('[data-letters="3"]');
    await page.click('#play');
    await page.locator('.word-input').waitFor();
    await solve(page);
    await page.locator('#share').waitFor();
    const words = await page.locator('.chain-word').allTextContents();
    const known = words.find((w) => definitions[w]);
    assert.ok(known, `no word in ${words} has a definition`);
    await page.click(`.chain-word >> text="${known}"`);
    const card = page.locator('.definition');
    assert.equal(await card.locator('.definition-text').textContent(), definitions[known][1]);
    assert.ok(await card.evaluate((el) => {
      const r = el.getBoundingClientRect();
      return r.left >= 0 && r.right <= innerWidth && r.top >= 0;
    }), 'the card fits on screen');
    assert.ok(await noSideScroll(page));
    // A scroll, as a phone's page settles, moves the card with its word.
    const before = await card.boundingBox();
    // Room to scroll, however short the results.
    await page.evaluate(() => (document.body.style.paddingBottom = '100vh'));
    const scrolled = await page.evaluate(() => { const y = scrollY; scrollBy(0, 40); return scrollY - y; });
    assert.equal(scrolled, 40);
    await page.waitForFunction((y) => document.querySelector('.definition')?.getBoundingClientRect().y !== y, before.y, { timeout: 2000 })
      .catch(() => {});
    assert.equal(await card.count(), 1, 'the card stays open through a scroll');
    const moved = await card.boundingBox();
    assert.ok(Math.abs(before.y - 40 - moved.y) <= 1, `card moved from ${before.y} to ${moved.y}`);
    await page.evaluate(() => { document.body.style.paddingBottom = ''; scrollTo(0, 0); });
    await page.keyboard.press('Escape');
    assert.equal(await card.count(), 0);
    // The last word sits at the right of its row: the card stays on screen there too.
    await page.click(`.chain-word >> text="${words.at(-1)}"`);
    if (size === 'phone') {
      const [word, box] = await Promise.all([page.locator('.chain-word').last().boundingBox(), card.boundingBox()]);
      assert.ok(word.x + word.width / 2 + box.width / 2 > SIZES.phone.viewport.width, 'centered, the card would overflow');
    }
    assert.ok(await card.evaluate((el) => el.getBoundingClientRect().right <= innerWidth));
  });
}

test('a word WordNet lacks gets a quip', async (t) => {
  const page = await open('phone', t);
  await page.click('[data-letters="3"]');
  await page.click('#play');
  await page.locator('.word-input').waitFor();
  await solve(page);
  await page.locator('#again').waitFor();
  await page.evaluate(() => {
    const b = document.querySelector('.chain-word');
    b.textContent = 'zzx';
    b.dataset.word = 'zzx';
  });
  await page.click('.chain-word >> text="zzx"');
  assert.ok((await page.locator('.definition-text').textContent()).length > 10);
  assert.equal(await page.locator('.definition-note').count(), 0);
});

test('About links the WordNet license as a page', async (t) => {
  const page = await open('phone', t);
  await page.click('#menu-open');
  await page.click('[data-page=About]');
  const href = await page.locator('a', { hasText: 'WordNet license' }).getAttribute('href');
  const response = await page.request.get(`${base}${href}`);
  assert.equal(response.headers()['content-type'], SCOWL_TYPE);
  assert.match(await response.text(), /Princeton/);
});

test('About links the SCOWL notice as a page, not a download', async (t) => {
  const page = await open('phone', t);
  await page.click('#menu-open');
  await page.click('[data-page=About]');
  const href = await page.locator('a', { hasText: 'copyright notice' }).getAttribute('href');
  const response = await page.request.get(`${base}${href}`);
  assert.equal(response.headers()['content-type'], SCOWL_TYPE);
  assert.match(await response.text(), /SCOWL/);
});

test('the site links to /play/, the URL the Worker serves without a redirect', async (t) => {
  const page = await open('phone', t);
  for (const path of ['/', '/support.html', '/privacy.html']) {
    await page.goto(`${base}${path}`);
    for (const href of await page.locator('a[href^="/play"]').evaluateAll((as) => as.map((a) => a.getAttribute('href')))) {
      assert.equal(href, '/play/', path);
    }
  }
  await page.goto(`${base}/`);
  assert.equal(await page.locator('nav a[href="/play/"]').count(), 1);
  await page.goto(`${base}/play/`);
  assert.equal(await page.locator('link[rel=canonical]').getAttribute('href'), 'https://wordchains.uk/play/');
});

test('the home page hero offers the App Store alone; Play stays in the nav', async (t) => {
  const page = await open('phone', t);
  await page.goto(`${base}/`);
  const actions = page.locator('.hero-actions a');
  assert.deepEqual(await actions.evaluateAll((as) => as.map((a) => a.className)), ['app-store-link']);
  assert.equal(await page.locator('nav a', { hasText: 'Play' }).getAttribute('href'), '/play/');
});

// iOS Safari opens the keyboard by shrinking the visual viewport and scrolling
// it down inside the page. The game follows it, so the header and input stay
// on screen. This stands in a fake visualViewport for the keyboard.
test('the game stays in the visible viewport when an on-screen keyboard opens', async (t) => {
  const context = await browser.newContext(SIZES.phone);
  t.after(() => context.close());
  await context.addInitScript(() => {
    const vv = new EventTarget();
    Object.assign(vv, { width: innerWidth, height: innerHeight, offsetTop: 0, offsetLeft: 0, scale: 1 });
    Object.defineProperty(window, 'visualViewport', { value: vv });
    window.openKeyboard = (height, offsetTop) => {
      Object.assign(vv, { height, offsetTop });
      vv.dispatchEvent(new Event('resize'));
      vv.dispatchEvent(new Event('scroll'));
    };
  });
  const page = await context.newPage();
  await page.goto(`${base}/play/`);
  await page.click('#play');
  await page.locator('.word-input').waitFor();
  await page.evaluate(() => window.openKeyboard(400, 250));
  const box = (s) => page.locator(s).boundingBox();
  const header = await box('.puzzle-header');
  const editor = await box('.word-editor');
  assert.equal(header.y, 250, 'the header sits at the top of the visible area');
  assert.equal(editor.y + editor.height, 650, 'the input sits just above the keyboard');
});

// iOS Safari closes the keyboard when Return submits a form, and when the
// field loses focus. Return is handled before the form sees it, and the field
// takes focus back after every submit, so the keyboard stays up.
test('submitting keeps the keyboard up', async (t) => {
  const page = await open('phone', t);
  await page.click('[data-letters="3"]');
  await page.click('#play');
  const input = page.locator('.word-input');
  await input.waitFor();
  // Refused words, so no submit can finish the puzzle and take the field away.
  await input.fill('zz');
  const returnHandled = await input.evaluate((el) => {
    const e = new KeyboardEvent('keydown', { key: 'Enter', bubbles: true, cancelable: true });
    el.dispatchEvent(e);
    return e.defaultPrevented;
  });
  assert.ok(returnHandled, 'Return never reaches the form as an implicit submit');
  assert.equal(await page.locator('.feedback').textContent(), 'Must be 3 letters', 'Return still submits');

  // Stand in for Safari dropping focus as the form submits.
  await page.evaluate(() => document.addEventListener('submit', () => document.activeElement.blur(), true));
  await input.fill('zzz');
  await page.tap('.submit');
  assert.ok(await input.evaluate((el) => el === document.activeElement), 'the field has focus after a submit');
});
