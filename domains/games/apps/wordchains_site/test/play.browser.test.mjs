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
const types = { '.html': 'text/html', '.js': 'text/javascript', '.css': 'text/css', '.txt': 'text/plain', '.png': 'image/png' };
const graph = new WordGraph(parseWords(readFileSync(join(root, 'play/words.txt'), 'utf8')));

let server;
let browser;
let base;

before(async () => {
  // Like the Worker's assets: /play/ serves play/index.html.
  server = createServer((req, res) => {
    let path = normalize(decodeURIComponent(new URL(req.url, 'http://x').pathname));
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

const SIZES = { phone: devices['iPhone 13'], desktop: { viewport: { width: 1280, height: 800 } } };

async function open(size, t) {
  const context = await browser.newContext(SIZES[size]);
  t.after(() => context.close());
  const page = await context.newPage();
  const errors = [];
  page.on('pageerror', (e) => errors.push(e.message));
  t.after(() => assert.deepEqual(errors, []));
  await page.goto(`${base}/play/`);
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

    for (let i = 0; i < 10 && !(await page.locator('.big-title').count()); i++) {
      await page.click('.hint');
      await page.keyboard.press('Enter');
    }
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

test('the daily challenge has no hint, and once solved shows its result instead of replaying', async (t) => {
  const page = await open('phone', t);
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
  const first = await page.locator('.ends').textContent();
  await solve(page);
  assert.equal(await page.locator('.solved').textContent(), '1');
  await page.waitForFunction((was) => document.querySelector('.ends').textContent !== was
    || document.querySelectorAll('.rung:not(.target)').length === 1, first);
  assert.equal(await page.locator('.rung:not(.target)').count(), 1);
});

test('the landing page links to /play', async (t) => {
  const page = await open('phone', t);
  await page.goto(`${base}/`);
  assert.equal(await page.locator('a.play-link').getAttribute('href'), '/play');
});
