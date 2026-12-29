// End-to-end test of the play page in a headless browser. Each part opens its
// own fresh page; a few parts run side by side.
//
// Needs Playwright with Chromium:
//   npm install playwright && npx playwright install chromium
// Build the page, serve it, then run the test (screenshots go to the folder given):
//   web/build.sh
//   python3 -m http.server 8765 --bind 127.0.0.1 -d web/dist &
//   node tests/web/test_ui.js /tmp/teko-shots
// A third argument runs only the parts whose name contains it. TEKO_ORIGIN is the
// page's address, if it is another one. TEKO_BROWSER=chrome uses the Chrome that is
// installed instead of Playwright's own browser.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

const { chromium } = require('playwright');
const assert = require('assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const ORIGIN = process.env.TEKO_ORIGIN || 'http://127.0.0.1:8765';
const URL = ORIGIN + '/index.html';
const OUT = process.argv[2] || fs.mkdtempSync(path.join(os.tmpdir(), 'teko-ui-'));
const ONLY = process.argv[3] || '';
const PHONE = { viewport: { width: 390, height: 844 }, isMobile: true, hasTouch: true };
fs.mkdirSync(OUT, { recursive: true });

const sq = (page, name) => page.locator(`.sq[data-sq="${name}"]`);
const label = (page, name) => sq(page, name).getAttribute('aria-label');
const centreOf = async (page, name) => { const r = await sq(page, name).boundingBox(); return [r.x + r.width / 2, r.y + r.height / 2]; };
const moveCount = (page) => page.locator('#moves .mv').count();
async function waitYourMove(page, timeout = 20000) {
  await page.waitForFunction(() => /^(Check! )?Your move/.test(document.getElementById('status').textContent), null, { timeout });
}
async function waitMoves(page, n, timeout = 20000) {
  await page.waitForFunction((k) => document.querySelectorAll('#moves .mv').length === k, n, { timeout });
}
// Opens the page with a saved game and settings, if given; reviews are quick
// unless the test asks for another depth.
async function start(page, saved) {
  if (page.url() === 'about:blank') await page.goto(URL);
  if (!saved) return;
  await page.evaluate((s) => localStorage.setItem('teko-play-v1', JSON.stringify({ color: 'w', reviewDepth: 'quick', ...s })), saved);
  await page.reload();
}
// Lets a part hold the engine back, to act at leisure while the engine is busy.
// Call it before start(). While held, the engine hears nothing (or everything but
// the kind of question named); window.asked lists what the page has asked.
async function holdable(page) {
  await page.addInitScript(() => {
    const W = window.Worker;
    window.asked = [];
    window.Worker = class extends W {
      postMessage(m) {
        window.asked.push(m.cmd);
        if (window.held && (!window.holds || window.holds === m.cmd)) window.held.push(() => super.postMessage(m));
        else super.postMessage(m);
      }
    };
  });
  return {
    hold: (cmd = '') => page.evaluate((c) => { window.held = []; window.holds = c; }, cmd),
    release: () => page.evaluate(() => { const all = window.held; window.held = null; all.forEach((send) => send()); }),
  };
}

// The parts, the longest first
const parts = [];
const part = (name, run, view) => parts.push({ name, run, view });

part('the game review', async ({ page, open }) => {
  // Game over card (restored: the player has just mated), See the board keeps it closed
  await start(page, { moves: ['e2e4', 'e7e5', 'f1c4', 'b8c6', 'd1h5', 'g8f6', 'h5f7'], color: 'w', level: 'full', defensive: true, flipped: false });
  await page.waitForSelector('#result:not([hidden])', { timeout: 20000 });
  assert.strictEqual(await page.textContent('#resultTitle'), 'You win!');
  assert.strictEqual(await page.textContent('#resultText'), 'Checkmate on move 4.');
  assert.strictEqual(await page.textContent('#evalnum'), '1-0', 'the evaluation bar shows the result');
  await page.click('#view');
  await page.click('#flip');
  assert.ok(await page.$eval('#result', (el) => el.hidden), 'card stays closed after a re-render');
  await page.click('#flip');

  // A finished game can be explored before any review: move a piece from an earlier position
  await page.click('#navFirst');
  await page.waitForFunction(() => document.querySelectorAll('.sq.mine').length > 0, null, { timeout: 20000 });
  await sq(page, 'e2').click();
  await sq(page, 'e4').click();
  await page.waitForFunction(() => document.getElementById('status').textContent === 'Exploring');
  await page.waitForFunction(() => document.querySelectorAll('#elines .eline').length === 3, null, { timeout: 20000 });
  await page.click('#live');
  await page.click('#navLast');

  // Game review: TekoEngine rates every move of the finished game
  assert.ok(!(await page.$eval('#gr', (el) => el.hidden)), 'the review card shows once the game is over');
  assert.strictEqual(await page.getAttribute('#grDepth [data-depth=quick]', 'aria-pressed'), 'true', 'a quick review here');
  await page.click('#grStart');
  await page.waitForSelector('#accYou', { timeout: 30000 });
  const accYou = +(await page.textContent('#accYou')), accEngine = +(await page.textContent('#accEngine'));
  assert.ok(accYou > accEngine && accEngine >= 0 && accYou <= 100, `accuracies: you ${accYou}, engine ${accEngine}`);
  const rated = await page.locator('#moves .mv').allTextContents();
  assert.strictEqual(rated[5], 'Nf6', 'the move text carries no mark');
  assert.strictEqual(await page.locator('#moves .mv').nth(5).locator('.ri.q-blunder').count(), 1, 'Nf6 is a blunder');
  assert.strictEqual(await page.locator('#moves .mv').nth(6).locator('.ri.q-best').count(), 1, 'the mate is the best move');
  assert.strictEqual(await page.locator('#moves .mv .ri').count(), 7, 'every move has its symbol');
  assert.strictEqual(await page.locator('#moves .mv').nth(6).getAttribute('aria-label'), 'Qxf7#, best');
  assert.strictEqual(await page.locator('#badges .ri[data-sq="f7"].q-best').count(), 1, 'the best-move symbol on the last move');
  assert.strictEqual(await page.locator('#status .ri.q-best').count(), 1, 'the symbol next to the move in the title');
  assert.strictEqual(await page.textContent('#status'), '4. Qxf7# is the best move');
  await page.locator('#moves .mv').nth(5).click();
  assert.strictEqual(await page.textContent('#status'), '3… Nf6 is a blunder');
  await page.waitForFunction(() => document.querySelectorAll('#badges .ri').length === 1 && document.querySelector('#badges .ri.q-blunder[data-sq="f6"]'));
  // once the threats are in: the move ignored Qxf7#, which the best move stops
  await page.waitForFunction(() => document.getElementById('info').textContent.includes('which stops Qxf7#'), null, { timeout: 20000 });
  const why = await page.textContent('#info');
  assert.ok(/^It ignores the threat of mate: Qxf7#\. Best was g6, which stops Qxf7#\./.test(why), why);
  // the best line plays itself on the board
  await page.click('#altActs [data-act=bestline]');
  await page.waitForFunction(() => document.getElementById('status').textContent === 'Best line');
  await page.waitForFunction(() => /^Best line: 3… g6/.test(document.getElementById('info').textContent), null, { timeout: 15000 });
  await page.click('#live');
  await page.locator('#moves .mv').nth(5).click();
  assert.ok(await page.locator('#arrows g').count() >= 1, 'an arrow shows the better move');
  const annotated = (await page.evaluate(() => {  // the PGN with the ratings
    let text = '';
    navigator.clipboard.writeText = async (t) => { text = t; };  // the clipboard belongs to the part that copies for real
    document.getElementById('resCopy').click();
    return new Promise((ok) => setTimeout(() => ok(text), 100));
  })).replace(/\s+/g, ' ');
  assert.ok(/Nf6\?\? \{\[%eval #1\] Blunder\. Best was /.test(annotated), 'the PGN explains the blunder: ' + annotated);
  assert.ok(/1\. e4\S* e5\S* 2\. Bc4\S* Nc6\S* 3\. Qh5\S* Nf6\?\? 4\. Qxf7# 1-0/.test(annotated.replace(/\{[^}]*\}\s*/g, '')),
            'the PGN carries the ratings: ' + annotated);
  assert.ok((await page.textContent('#rateYou')).startsWith('Game rating'), 'an estimated game rating');
  assert.strictEqual(await page.locator('#grPhases .pill').count(), 6, 'phase grades for both sides');
  await page.waitForFunction(() => document.querySelectorAll('#elines .eline').length === 3, null, { timeout: 20000 });
  await page.screenshot({ path: OUT + '/review.png' });
  await page.locator('#grGraph').scrollIntoViewIfNeeded();
  const graph = await page.locator('#grGraph').boundingBox();
  await page.mouse.click(graph.x + 2, graph.y + graph.height / 2);
  assert.strictEqual(await page.textContent('#status'), 'Start position', 'the graph jumps to the start');
  await page.click('#grNext');
  assert.strictEqual(await page.textContent('#status'), '3… Nf6 is a blunder', 'the next key moment');
  // Explore: a move on the board of a reviewed game starts a line of its own
  await page.click('#navFirst');
  await page.waitForFunction(() => document.querySelectorAll('#elines .eline').length === 3, null, { timeout: 20000 });
  await page.waitForFunction(() => document.querySelectorAll('.sq.mine').length > 0);
  await sq(page, 'd2').click();
  await sq(page, 'd4').click();
  await page.waitForFunction(() => document.getElementById('status').textContent === 'Exploring');
  assert.ok((await page.textContent('#info')).startsWith('Your line: 1. d4'));
  await page.waitForFunction(() => document.querySelectorAll('#elines .eline').length === 3, null, { timeout: 20000 });
  await page.click('#live');
  assert.strictEqual(await page.textContent('#status'), 'Start position', 'back from exploring');
  await page.reload();
  await page.waitForSelector('#accYou', { timeout: 20000 });
  assert.strictEqual(+(await page.textContent('#accYou')), accYou, 'the review survives a reload');
  assert.ok(await page.$eval('#result', (el) => el.hidden), 'no result card over a reviewed game');
  // the same review on a phone
  const saved = await page.evaluate(() => ({ play: localStorage.getItem('teko-play-v1'), review: localStorage.getItem('teko-review-v1') }));
  const pp = await open(PHONE);
  await pp.addInitScript((st) => { localStorage.setItem('teko-play-v1', st.play); localStorage.setItem('teko-review-v1', st.review); }, saved);
  await pp.goto(URL);
  await pp.waitForSelector('#accYou', { timeout: 20000 });
  await pp.screenshot({ path: OUT + '/phone-review.png', fullPage: true });
  assert.ok(!(await pp.evaluate(() => document.documentElement.scrollWidth > window.innerWidth)), 'no horizontal overflow with the review');
  await page.click('#undo');
  await waitYourMove(page);
  assert.ok(await page.$eval('#gr', (el) => el.hidden), 'take back drops the review');
  assert.strictEqual(await page.locator('#moves .ri').count(), 0, 'no ratings in a game that goes on');
  await page.waitForFunction(() => !document.querySelector('#badges .ri'));
});

part('nothing jumps', async ({ page, open }) => {
  // On a slow connection the board comes before the fonts and the engine, and
  // nothing moves when they arrive: for a new game, one in progress, one rated
  // as it is played, a finished and a reviewed one
  const moves = 'e2e4 e7e5 g1f3 b8c6 f1c4 g8f6 d2d3 f8c5 c2c3 d7d6 e1g1 e8g8 b1d2 a7a6'.split(' ');
  const mate = 'e2e4 e7e5 f1c4 b8c6 d1h5 g8f6 h5f7'.split(' ');
  const kept = () => page.evaluate(() => ({ ...localStorage })), games = { new: {} };
  await start(page, { moves });
  await waitYourMove(page);
  games['in progress'] = await kept();
  await start(page, { moves, liveRate: true });
  await page.waitForFunction((n) => document.querySelectorAll('#moves .mv .ri').length === n && !document.querySelector('.typing'), moves.length, { timeout: 30000 });
  games.rated = await kept();
  await start(page, { moves: mate });
  await page.waitForSelector('#result:not([hidden])', { timeout: 20000 });
  games.finished = await kept();
  await page.click('#resReview');
  await page.waitForSelector('#accYou', { timeout: 30000 });
  games.reviewed = await kept();

  const late = (ms) => async (route) => { await new Promise((ok) => setTimeout(ok, ms)); await route.continue().catch(() => {}); };
  await Promise.all(Object.entries({ computer: {}, 'narrow window': { viewport: { width: 720, height: 900 } }, phone: PHONE }).map(async ([screen, view]) => {
    for (const [game, stored] of Object.entries(games)) {
      const p = await open(view), name = `${game} game, ${screen}`;
      await p.route(/\/(js|shared)\//, late(40));
      await p.route(/js\/main\.js/, late(700));  // after the fonts, so the page is always seen before its program runs too
      await p.route(/fonts\.css/, late(400));
      await p.route(/\.wasm/, late(500));
      await p.addInitScript((s) => {
        Object.assign(localStorage, s);
        window.moved = [];
        const nameOf = (n) => (n ? n.id || n.className || n.nodeName : '?');
        new PerformanceObserver((l) => { for (const e of l.getEntries()) window.moved.push([e.value, ...e.sources.map((x) => nameOf(x.node))]); })
          .observe({ type: 'layout-shift', buffered: true });
      }, stored);
      await p.goto(URL, { waitUntil: 'commit' });
      await p.waitForSelector('.sq');
      if (game === 'new') {
        assert.strictEqual(await p.textContent('#status'), 'Starting the engine…');
      } else if (game === 'rated') {
        assert.strictEqual(await p.locator('#moves .mv .ri').count(), moves.length, 'the ratings are there at once');
      }
      if (game === 'new') {
        await waitYourMove(p);
        const [view1, fonts] = await p.evaluate(() => [performance.getEntriesByName('first-contentful-paint')[0].startTime,
                                                        performance.getEntriesByType('resource').find((e) => e.name.endsWith('fonts.css')).responseEnd]);
        assert.ok(view1 < fonts, `the first view (${view1 | 0} ms) comes before the fonts (${fonts | 0} ms)`);
      }
      await p.waitForFunction(() => !document.querySelector('.late, .typing') && !/^(Starting|Thinking)/m.test(document.getElementById('elines').innerText), null, { timeout: 20000 });
      await p.waitForTimeout(400);
      const moved = await p.evaluate(() => window.moved);  // a card that moves by a line of text counts about 0.01
      assert.ok(moved.reduce((sum, m) => sum + m[0], 0) < 0.001, `${name}: these moved while loading: ${JSON.stringify(moved)}`);
      if (game === 'reviewed') {  // the step buttons stay where they are from move to move
        await p.click('#navFirst');
        const at = () => p.evaluate(() => document.getElementById('navNext').getBoundingClientRect().top + scrollY), top = await at();
        for (let n = 1; n <= mate.length; n++) {
          await p.$eval('#navNext', (b) => b.click());
          assert.ok(Math.abs(await at() - top) < 1, `${name}: the step buttons moved at move ${n}`);
        }
      }
      await p.context().close();
    }
  }));
});

part('when something cannot load', async ({ open }) => {
  for (const [what, says] of [[/js\/play\.js/, 'The page did not load completely'], [/teko\.wasm/, 'The engine could not start']]) {
    const p = await open({}, false);
    await p.route(what, (route) => route.abort());
    await p.goto(URL);
    await p.waitForFunction((t) => document.getElementById('status').textContent.startsWith(t), says, { timeout: 15000 });
  }
});

part('smooth play and the coach', async ({ page }) => {
  // Smooth play with live ratings: a click move keeps sliding (nothing
  // redraws the board under it), the squares are never rebuilt, a piece stays
  // the same element while later moves and ratings arrive, and the coach notes
  // your move with its symbol
  await start(page, { moves: [], color: 'w', scale: 'cf', cf: 800, defensive: true, flipped: false, liveRate: true });
  await waitYourMove(page);
  await page.evaluate(() => { for (const el of document.querySelectorAll('.sq')) el.dataset.probe = '1'; });
  await sq(page, 'e2').click();
  await sq(page, 'e4').click();
  const sliding = await page.evaluate(() => new Promise((ok) => {
    const t0 = performance.now();
    const tick = () => {  // once the pawn is on e4, it must still be sliding a frame later
      const pc = document.querySelector('.sq[data-sq="e4"] .pc:not(.gone)');
      if (pc) { requestAnimationFrame(() => ok(pc.isConnected && pc.getAnimations().some((a) => a.playState === 'running'))); return; }
      if (performance.now() - t0 > 5000) { ok(false); return; }
      requestAnimationFrame(tick);
    };
    tick();
  }));
  assert.ok(sliding, 'the moved pawn slides without being cut off');
  await page.waitForFunction(() => /^1\. e4 is /.test(document.getElementById('bubble').textContent), null, { timeout: 20000 });
  assert.strictEqual(await page.locator('#bubble .row .ri').count() >= 1, true, 'the coach note has the symbol');
  await page.evaluate(() => { document.querySelector('.sq[data-sq="e4"] .pc:not(.gone)').dataset.probe = 'e4'; });
  await waitMoves(page, 2);
  await page.waitForFunction(() => document.querySelectorAll('#moves .mv .ri').length === 2, null, { timeout: 20000 });
  assert.ok(await page.evaluate(() => [...document.querySelectorAll('.sq')].every((el) => el.dataset.probe === '1')), 'the squares are never rebuilt');
  assert.strictEqual(await page.locator('.sq[data-sq="e4"] .pc[data-probe="e4"]').count(), 1, 'the pawn on e4 was never redrawn');
  await page.waitForTimeout(600);
  await page.screenshot({ path: OUT + '/coach.png' });
});

part('a game by clicks and drags', async ({ page }) => {
  // Click-to-move e2-e4; the engine replies
  await start(page, { cf: 800 });
  await waitYourMove(page);
  await sq(page, 'e2').click();
  assert.strictEqual(await page.locator('.sq.tgt').count(), 2, 'two target dots for e2');
  await sq(page, 'e4').click();
  await waitMoves(page, 2);
  await waitYourMove(page);
  const replyInfo = await page.textContent('#info');
  console.log('after 1.e4:', replyInfo);
  assert.ok(/from its opening book$/.test(replyInfo), 'at Casual it answers 1.e4 from its human book');

  // Live ratings: switched on mid-game, the moves so far get rated, each
  // with its symbol on the board, in the move list and in the coach's note
  await page.check('#liveRate');
  await page.waitForFunction(() => /^1\. e4 is /.test(document.getElementById('bubble').textContent) &&
                             document.querySelectorAll('#moves .mv .ri').length === 2, null, { timeout: 20000 });
  console.log('coach:', await page.textContent('#bubble'));
  assert.strictEqual(await page.locator('#bubble .ri').count() >= 1, true, 'a symbol in the coach note');
  const lastTo = await page.evaluate(() => JSON.parse(localStorage.getItem('teko-play-v1')).moves[1].slice(2, 4));
  await page.waitForFunction((sq) => document.querySelector(`#badges .ri[data-sq="${sq}"]`), lastTo, { timeout: 5000 });
  assert.strictEqual(await page.locator('#badges .ri').count(), 1, 'one symbol on the board, on the last move');
  await page.uncheck('#liveRate');
  await page.waitForFunction(() => document.getElementById('coach').hidden && !document.querySelector('#moves.rated'));

  // Drag g1 to f3
  await page.locator('#board').scrollIntoViewIfNeeded();  // the settings scrolled it away
  await page.waitForTimeout(100);
  const a = await sq(page, 'g1').boundingBox(), b = await sq(page, 'f3').boundingBox();
  await page.mouse.move(a.x + a.width / 2, a.y + a.height / 2);
  await page.mouse.down();
  await page.mouse.move(a.x + a.width / 2 + 20, a.y + a.height / 2 - 20, { steps: 4 });
  await page.mouse.move(b.x + b.width / 2, b.y + b.height / 2, { steps: 8 });
  await page.mouse.up();
  await waitMoves(page, 4);
  await waitYourMove(page);

  // Take back removes my move and the reply; 5. an illegal click does nothing
  await page.click('#undo');
  await waitMoves(page, 2);
  await waitYourMove(page);
  await sq(page, 'e4').click();
  await sq(page, 'e6').click();
  assert.strictEqual(await moveCount(page), 2);
  await sq(page, 'e4').click();
  assert.strictEqual(await page.locator('.sq.sel').count(), 1);
  await sq(page, 'e4').click();  // a second click on the selected pawn drops the selection
  assert.strictEqual(await page.locator('.sq.sel').count(), 0);
});

part('stepping, hint, PGN, resigning', async ({ page }) => {
  // Start position, step forward with the keyboard, click the board to return
  await start(page, { moves: ['e2e4', 'e7e5'], cf: 800 });
  await waitYourMove(page);
  await page.click('#navFirst');
  assert.strictEqual(await page.textContent('#status'), 'Start position');
  assert.ok((await label(page, 'e2')).includes('white pawn'));
  assert.strictEqual(await label(page, 'e4'), 'e4');
  await page.keyboard.press('ArrowRight');
  assert.ok((await page.textContent('#status')).startsWith('Move 1. e4'));
  assert.ok((await label(page, 'e4')).includes('white pawn'));
  await sq(page, 'a3').click();
  await waitYourMove(page);

  // Hint: an arrow and a suggestion
  await page.click('#hint');
  await page.waitForSelector('#arrows g', { state: 'attached', timeout: 15000 });
  assert.ok((await page.textContent('#info')).startsWith('Hint: '));
  console.log('hint:', await page.textContent('#info'));

  // Play d2-d4 at Strong; copy the game as PGN
  await page.click('#levels [data-level=strong]');
  await sq(page, 'd2').click();
  await sq(page, 'd4').click();
  await waitMoves(page, 4);
  assert.strictEqual(await page.locator('#arrows g').count(), 0, 'the hint arrow goes after a move');
  await waitYourMove(page);
  await page.click('#copyPgn');
  await page.waitForSelector('#toast:not([hidden])');
  const pgn = await page.evaluate(() => navigator.clipboard.readText());
  assert.ok(/\[White "You"\]/.test(pgn) && /1\. e4 \S+ 2\. d4 \S+ \*/.test(pgn), 'PGN text: ' + pgn);
  await page.click('#levels [data-level=full]');
  await page.screenshot({ path: OUT + '/desktop.png' });
  console.log('desktop info:', await page.textContent('#info'), '|', await page.textContent('#pv'));

  // Resign takes two clicks; the result card; take back resumes
  await page.click('#resign');
  assert.strictEqual(await page.textContent('#resignLabel'), 'Confirm');
  await page.click('#resign');
  await page.waitForSelector('#result:not([hidden])');
  assert.strictEqual(await page.textContent('#resultTitle'), 'TekoEngine wins');
  assert.strictEqual(await page.textContent('#resultText'), 'You resigned.');
  await page.screenshot({ path: OUT + '/result.png' });
  await page.click('#view');
  assert.ok(await page.$eval('#result', (el) => el.hidden));
  await page.click('#undo');
  await waitYourMove(page);
}, { permissions: ['clipboard-read', 'clipboard-write'] });

part('retrying mistakes', async ({ page }) => {
  // Retry your mistakes (restored: the player is mated after 2.g4)
  await start(page, { moves: ['f2f3', 'e7e5', 'g2g4', 'd8h4'], color: 'w', level: 'full', defensive: true, flipped: false });
  await page.waitForSelector('#result:not([hidden])', { timeout: 20000 });
  await page.click('#resReview');
  await page.waitForSelector('#grRetry', { timeout: 30000 });
  assert.strictEqual(await page.locator('#moves .mv').nth(2).locator('.ri.q-blunder').count(), 1, 'g4 is a blunder');
  await page.click('#grRetry');
  await page.waitForFunction(() => /^Retry 1 of \d+$/.test(document.getElementById('status').textContent));
  const tries = +(await page.textContent('#status')).split(' of ')[1];
  for (let i = 0; i < tries; i++) {
    const g4 = await page.locator('#info').textContent();
    if (g4.includes('2. g4')) {  // play the same blunder again: not accepted
      await page.waitForFunction(() => document.querySelectorAll('.sq.mine').length > 0);
      await sq(page, 'g2').click();
      await sq(page, 'g4').click();
      await page.waitForFunction(() => document.getElementById('info').textContent.includes('Try again'), null, { timeout: 15000 });
    }
    await page.click('#altActs [data-act=solution]');
    assert.ok((await page.textContent('#info')).startsWith('The best move was'));
    await page.click('#altActs [data-act=next]');
  }
  assert.strictEqual(await page.textContent('#status'), 'Retry finished');
  await page.click('#altActs [data-act=exit]');
  assert.ok((await page.textContent('#status')).includes(' is '), 'back in the review');
  // Once a game is over, New game has taken Resign's place under the board
  assert.ok(await page.$eval('#resign', (e) => e.hidden));
  await page.click('#rematch');
  await waitYourMove(page);
  assert.strictEqual(await moveCount(page), 0, 'a new game');
  assert.ok(await page.$eval('#rematch', (e) => e.hidden) && !(await page.$eval('#resign', (e) => e.hidden)));
});

part('while the engine is busy', async ({ page }) => {
  // The engine answers one question at a time, so it can be in the middle of an
  // analysis when you do something; what you do must show all the same
  const engine = await holdable(page);
  const shows = () => page.evaluate(() => ({ moves: document.querySelectorAll('#moves .mv').length, status: document.getElementById('status').textContent,
                                             movable: document.querySelectorAll('.sq.mine').length }));
  await start(page, { moves: ['e2e4', 'e7e5', 'g1f3', 'b8c6'], cf: 800 });
  await waitYourMove(page);
  await engine.hold();
  await sq(page, 'f1').click();
  await sq(page, 'c4').click();
  assert.ok((await label(page, 'c4')).includes('white bishop') && await label(page, 'f1') === 'f1', 'your move shows at once');
  await page.click('#undo');
  assert.ok((await label(page, 'f1')).includes('white bishop'), 'taking it back too');
  assert.deepStrictEqual(await shows(), { moves: 4, status: 'Your move', movable: 16 });
  await page.click('#newGame');
  assert.deepStrictEqual(await shows(), { moves: 0, status: 'Your move', movable: 16 }, 'and a new game');
  await engine.release();
  await sq(page, 'e2').click();
  await sq(page, 'e4').click();
  await waitMoves(page, 2);
  await waitYourMove(page);

  // One of your games opens in one go, when the engine has answered about it
  await start(page, { moves: ['e2e4', 'e7e5', 'g1f3', 'b8c6'], cf: 800 });
  await waitYourMove(page);
  await page.click('#resign');
  await page.click('#resign');
  await page.waitForSelector('#result:not([hidden])');
  await start(page, { moves: ['d2d4', 'd7d5'], cf: 800 });
  await waitYourMove(page);
  await page.click('#historyBtn');
  await page.waitForSelector('#historyBox:not([hidden])');
  await engine.hold();
  await page.locator('#histList [data-open]').first().click();  // a game is in progress: it asks first
  await page.locator('#histList [data-open]').first().click();
  await page.waitForSelector('#historyBox', { state: 'hidden' });
  assert.deepStrictEqual(await shows(), { moves: 2, status: 'Your move', movable: 16 }, 'the game on the board stays');
  await engine.release();
  await waitMoves(page, 4);
  assert.strictEqual(await page.textContent('#status'), 'TekoEngine wins');

  // Exploring: the legal moves are asked for before the best lines, which take longer
  await page.waitForFunction(() => document.querySelectorAll('#elines .eline').length === 3, null, { timeout: 20000 });
  await page.evaluate(() => { window.asked = []; });
  await sq(page, 'f1').click();
  await sq(page, 'c4').click();
  assert.deepStrictEqual(await page.evaluate(() => window.asked), ['state', 'analyse']);
});

part('premoves', async ({ page }) => {
  // Premoves: while the engine thinks, drag Ng1-f3 to queue it; a right-click cancels it;
  //      queued again by two clicks, it is played as soon as the engine has moved
  const engine = await holdable(page);
  await start(page, { moves: ['a2a3', 'h7h5', 'h2h4', 'a7a5'], cf: 800 });
  await waitYourMove(page);
  await engine.hold('think');
  await sq(page, 'b2').click();
  await sq(page, 'b3').click();
  await page.waitForFunction(() => document.getElementById('status').textContent.startsWith('Thinking'));
  const [x0, y0] = await centreOf(page, 'g1');
  const [x1, y1] = await centreOf(page, 'f3');
  await page.mouse.move(x0, y0);
  await page.mouse.down();
  await page.mouse.move(x1, y1, { steps: 6 });
  await page.mouse.up();
  assert.strictEqual(await page.locator('.sq.pre').count(), 2, 'premove squares shown');
  assert.ok((await label(page, 'f3')).includes('white knight'), 'the knight waits on its premove square');
  await sq(page, 'd4').click({ button: 'right' });
  assert.strictEqual(await page.locator('.sq.pre').count(), 0, 'a right-click cancels the premove');
  await sq(page, 'g1').click();
  await sq(page, 'f3').click();
  assert.strictEqual(await page.locator('.sq.pre').count(), 2, 'premove by two clicks');
  await engine.release();
  await waitMoves(page, 8, 30000);
  await waitYourMove(page, 30000);
  assert.strictEqual(await page.locator('#moves .mv').nth(6).textContent(), 'Nf3', 'the premove was played');
});

part('a standard review', async ({ page }) => {
  // A standard review: the quick pass first, then every rating sharpens (the
  // sharpening bar grows in place)
  await start(page, { moves: ['f2f3', 'e7e5', 'g2g4', 'd8h4'], color: 'w', level: 'full', defensive: true, flipped: false, reviewDepth: 'standard' });
  await page.waitForSelector('#result:not([hidden])', { timeout: 20000 });
  await page.click('#resReview');
  await page.waitForSelector('#accYou', { timeout: 30000 });
  await page.waitForSelector('#grSharp:not([hidden])', { timeout: 10000 });
  await page.evaluate(() => { document.getElementById('grSharpBar').dataset.probe = '1'; });
  await page.waitForFunction(() => { const b = document.getElementById('grSharpBar'); return !b || b.dataset.probe !== '1' || +b.getAttribute('aria-valuenow') >= 2 || document.getElementById('grSharp').hidden; }, null, { timeout: 20000 });
  assert.strictEqual(await page.$eval('#grSharpBar', (e) => e.dataset.probe), '1', 'the sharpening bar is updated in place');
  await page.waitForSelector('#grSharp', { state: 'hidden', timeout: 30000 });
  assert.strictEqual(await page.evaluate(() => JSON.parse(localStorage.getItem('teko-review-v1')).depth), 'standard', 'a standard review is kept');
});

part('your games', async ({ page }) => {
  // Your games: finished games are kept with their result, open again with
  // their review, and can be deleted
  // two finished games, the first one reviewed, then one in progress
  for (const moves of [['e2e4', 'e7e5', 'f1c4', 'b8c6', 'd1h5', 'g8f6', 'h5f7'], ['f2f3', 'e7e5', 'g2g4', 'd8h4']]) {
    await start(page, { moves: moves.slice(0, -1), color: moves.length % 2 ? 'w' : 'b' });
    await waitYourMove(page);
    const last = moves[moves.length - 1];
    await sq(page, last.slice(0, 2)).click();
    await sq(page, last.slice(2, 4)).click();
    await page.waitForSelector('#result:not([hidden])', { timeout: 20000 });
    if (moves.length === 7) { await page.click('#resReview'); await page.waitForSelector('#accYou', { timeout: 30000 }); }
  }
  await start(page, { moves: ['e2e4', 'e7e5'] });
  await waitYourMove(page);
  await page.click('#historyBtn');
  await page.waitForSelector('#historyBox:not([hidden])');
  assert.strictEqual(await page.locator('#histList .hrow').count(), 2, 'finished games are listed');
  assert.ok(/^\d+ games?: \d+ wins?, /.test(await page.textContent('#histStats')), await page.textContent('#histStats'));
  await page.locator('#historyBox .card').screenshot({ path: OUT + '/history.png' });
  const won = page.locator('#histList .hrow', { hasText: 'accuracy' }).filter({ hasText: 'Win' }).first();
  await won.locator('[data-open]').click();  // a game is in progress: it asks first
  assert.strictEqual(await won.locator('[data-open]').textContent(), 'Leave this game?');
  await won.locator('[data-open]').click();
  await page.waitForSelector('#historyBox', { state: 'hidden' });
  await page.waitForSelector('#accYou', { timeout: 10000 });  // its review is back at once
  assert.strictEqual(await page.locator('#moves .mv').nth(5).locator('.ri.q-blunder').count(), 1, 'the reopened review');
  await page.click('#historyBtn');
  await page.waitForSelector('#historyBox:not([hidden])');
  const listed = await page.locator('#histList .hrow').count();
  await page.locator('#histList .hrow [data-del]').last().click();
  assert.strictEqual(await page.locator('#histList .hrow').count(), listed - 1, 'a game deleted');
  await page.click('#historyClose');
  await page.waitForSelector('#historyBox', { state: 'hidden' });
});

part('strengths', async ({ page }) => {
  // Loads, engine starts, White to move, player bars
  await start(page);
  await waitYourMove(page);
  assert.strictEqual(await page.locator('.sq .pc:not(.gone)').count(), 32);
  assert.ok((await page.textContent('#pTop')).includes('TekoEngine'));
  assert.ok((await page.textContent('#pBottom')).includes('You'));
  await page.click('#levels [data-level=casual]');
  assert.strictEqual(await page.getAttribute('#levels [data-level=casual]', 'aria-checked'), 'true');
  assert.strictEqual(await page.getAttribute('#scaleCf', 'aria-pressed'), 'true', 'Chess.com feel is the default scale');
  const casual = await page.getAttribute('#levels [data-level=casual]', 'data-elo');
  assert.strictEqual(await page.inputValue('#elo'), casual);
  assert.ok((await page.textContent('#lvlDesc')).includes(`rated about ${casual} on Chess.com`));
  // The slider sets any strength in steps of 50; its top end is full strength
  const slide = (v) => page.$eval('#elo', (el, x) => { el.value = x === 'max' ? el.max : x; el.dispatchEvent(new Event('input', { bubbles: true })); }, v);
  await slide('1450');
  assert.strictEqual(await page.textContent('#eloOut'), '1450');
  assert.strictEqual(await page.locator('#levels [aria-checked=true]').count(), 0, 'no preset is 1450');
  assert.ok((await page.textContent('#pTop')).includes('1450 · Chess.com feel'), 'the engine bar shows the strength');
  await slide('max');
  assert.strictEqual(await page.textContent('#eloOut'), 'Full');
  assert.strictEqual(await page.getAttribute('#levels [data-level=full]', 'aria-checked'), 'true');
  // The Real-feel scale keeps its own setting and presets
  await page.click('#scaleReal');
  assert.strictEqual(await page.getAttribute('#levels [data-level=casual]', 'data-elo'), '1000');
  await page.click('#levels [data-level=casual]');
  assert.strictEqual(await page.textContent('#eloOut'), '1000 Elo');
  assert.ok((await page.textContent('#pTop')).includes('1000 Elo · Real feel'));
  await page.click('#scaleCf');
  assert.strictEqual(await page.textContent('#eloOut'), 'Full', 'each scale keeps its own value');
  await page.click('#levels [data-level=casual]');
});

part('dragging, marks and arrows', async ({ page }) => {
  // Dragging: the piece lifts at once, the square under it is outlined, and an
  //     illegal drop flies back to where it was
  await start(page, { moves: ['e2e4', 'e7e5'] });
  await waitYourMove(page);
  let [x0, y0] = await centreOf(page, 'd2');
  await page.mouse.move(x0, y0);
  await page.mouse.down();
  assert.strictEqual(await page.locator('.ghost').count(), 1, 'the piece is picked up on press');
  assert.strictEqual(await page.locator('.sq[data-sq="d2"] .pc.lift').count(), 1, 'its square is left empty');
  const [x1, y1] = await centreOf(page, 'd5');
  await page.mouse.move(x1, y1, { steps: 6 });
  assert.strictEqual(await page.getAttribute('.sq.hov', 'data-sq'), 'd5', 'hover outline under the piece');
  await page.mouse.up();
  await page.waitForTimeout(350);
  assert.strictEqual(await page.locator('.ghost').count(), 0);
  assert.strictEqual(await page.locator('.sq[data-sq="d2"] .pc:not(.lift)').count(), 1, 'the pawn is back on d2');
  assert.strictEqual(await moveCount(page), 2, 'no move made');

  // Right-click marks a square, right-drag draws an (L-shaped) arrow, a left click clears them
  await sq(page, 'e4').click({ button: 'right' });
  assert.strictEqual(await page.getAttribute('.sq.mk', 'data-sq'), 'e4');
  [x0, y0] = await centreOf(page, 'b1');
  const [x2, y2] = await centreOf(page, 'c3');
  await page.mouse.move(x0, y0);
  await page.mouse.down({ button: 'right' });
  await page.mouse.move(x2, y2, { steps: 6 });
  await page.mouse.up({ button: 'right' });
  assert.strictEqual(await page.locator('#arrows g').count(), 1, 'one arrow drawn');
  assert.strictEqual((await page.getAttribute('#arrows polyline', 'points')).split(' ').length, 3, 'knight arrows bend');
  await sq(page, 'a6').click();
  assert.strictEqual(await page.locator('.sq.mk').count() + await page.locator('#arrows g:not(.out)').count(), 0, 'left click clears marks');
  await page.waitForFunction(() => !document.querySelector('#arrows g'), null, { timeout: 2000 });  // after fading out
});

part('playing Black', async ({ page }) => {
  await start(page, { cf: 800 });
  await waitYourMove(page);
  await page.click('#asBlack');
  await page.click('#newGame');
  await waitMoves(page, 1);
  await waitYourMove(page);
  assert.strictEqual(await page.$eval('.sq:last-child', (el) => el.dataset.sq), 'a8', 'flipped board');
  assert.ok((await page.textContent('#pBottom')).includes('You'));
});

part('castling and en passant', async ({ page }) => {
  // Castling and en passant replay correctly in review mode
  await start(page, { moves: ['e2e4', 'g8f6', 'e4e5', 'd7d5', 'e5d6', 'e7d6', 'g1f3', 'f8e7', 'f1e2', 'e8g8', 'e1g1', 'b8c6'],
                        color: 'w', level: 'casual', defensive: true, flipped: false });
  await waitYourMove(page);
  await page.click('#navPrev');
  assert.ok((await page.textContent('#status')).startsWith('Move 6. O-O'));
  for (const [s, want] of [['g1', 'white king'], ['f1', 'white rook'], ['g8', 'black king'], ['f8', 'black rook'],
                           ['d6', 'black pawn'], ['e7', 'black bishop'], ['e2', 'white bishop']]) {
    assert.ok((await label(page, s)).includes(want), `${s} should hold a ${want}`);
  }
  for (const s of ['e1', 'h1', 'e8', 'h8', 'd5', 'e5', 'd7']) assert.strictEqual(await label(page, s), s, `${s} should be empty`);
  await page.keyboard.press('End');
  await waitYourMove(page);
});

part('promotion, older settings', async ({ page }) => {
  // Promotion picker (restored game: White plays bxa8=N)
  await start(page, { moves: ['a2a4', 'b7b5', 'a4b5', 'a7a6', 'b5a6', 'c8b7', 'a6b7', 'g8f6'], color: 'w', level: 'beginner', defensive: true, flipped: false });
  await waitYourMove(page);
  assert.strictEqual(await page.textContent('#eloOut'), await page.getAttribute('#levels [data-level=beginner]', 'data-elo'),
                     'a level name saved by an earlier version becomes its Chess.com-feel rating');
  await sq(page, 'b7').click();
  await sq(page, 'a8').click();
  await page.waitForSelector('#promo:not([hidden])');
  await page.click('#promo button[aria-label=knight]');
  await waitMoves(page, 10);
  assert.ok((await page.locator('#moves .mv').nth(8).textContent()).startsWith('bxa8=N'));
  await waitYourMove(page);
  await page.click('#navPrev');
  assert.ok((await label(page, 'a8')).includes('white knight'), 'promoted knight in review');
  await page.click('#navLast');

  // An Elo chosen on the earlier Elo slider stays on the Real-feel scale
  await start(page, { moves: ['e2e4'], color: 'w', elo: 1600, defensive: true, flipped: false });
  await waitYourMove(page);
  assert.strictEqual(await page.getAttribute('#scaleReal', 'aria-pressed'), 'true');
  assert.strictEqual(await page.textContent('#eloOut'), '1600 Elo');
  // Your games names the strengths as the page does now, also where an earlier version wrote them
  await page.evaluate(() => localStorage.setItem('teko-history-v1', JSON.stringify([{ id: 'old', date: 0, moves: ['e2e4'], color: 'w',
    strength: '1200 · chess.com feel', result: { kind: 'draw', tag: '1/2-1/2', title: 'Draw', text: 'The game is drawn.' }, opening: '' }])));
  await page.reload();
  await page.click('#historyBtn');
  assert.strictEqual(await page.textContent('#histList .hmain b'), 'You (White) vs 1200 · Chess.com feel');
});

part('looks', async ({ page }) => {
  await start(page, { moves: ['e2e4', 'e7e5'] });
  await waitYourMove(page);
  // Board colours, piece styles and the page theme apply at once and are kept
  await page.click('#boards [data-board-opt=brown]');
  await page.waitForTimeout(450);  // the squares fade to their new colours
  assert.strictEqual(await page.$eval('.sq.l:not(.last):not(.sel)', (e) => getComputedStyle(e).backgroundColor), 'rgb(240, 217, 181)', 'brown squares');
  await page.click('#pieceStyles [data-pieces-opt=wood]');
  assert.ok((await page.$eval('#board .pc.w', (e) => getComputedStyle(e).getPropertyValue('--fill'))).includes('ww'), 'wood pieces');
  await page.click('#pageThemes [data-page=dark]');
  await page.locator('#setCard').screenshot({ path: OUT + '/looks.png' });
  await page.reload();
  await waitYourMove(page);
  assert.deepStrictEqual(await page.evaluate(() => { const d = document.documentElement.dataset; return [d.board, d.pieces, d.page]; }),
                         ['brown', 'wood', 'dark'], 'the looks are kept');
  assert.strictEqual(await page.getAttribute('#boards [data-board-opt=brown]', 'aria-checked'), 'true');
  await page.screenshot({ path: OUT + '/brown-wood.png' });
  for (const sel of ['#boards [data-board-opt=green]', '#pieceStyles [data-pieces-opt=classic]', '#pageThemes [data-page=auto]']) await page.click(sel);
});

part('the phone layout', async ({ page }) => {
  // Phones: the settings fold behind their heading, and the moves are one strip
  // scrolled to the newest move
  await start(page, { moves: ['e2e4', 'e7e5', 'g1f3', 'b8c6', 'f1c4', 'g8f6', 'd2d3', 'f8c5', 'c2c3', 'd7d6', 'e1g1', 'e8g8', 'b1d2', 'a7a6'] });
  await waitYourMove(page);
  assert.ok(await page.$eval('#setBody', (e) => e.hidden), 'settings are folded on a phone');
  await page.click('#setFold');
  await page.waitForFunction(() => !document.getElementById('setBody').hidden && document.getElementById('setFold').getAttribute('aria-expanded') === 'true');
  await page.waitForFunction(() => document.getElementById('moves').scrollLeft > 0, null, { timeout: 5000 });
  const sm = await page.$eval('#moves', (e) => ({ sw: e.scrollWidth, cw: e.clientWidth, h: e.clientHeight }));
  assert.ok(sm.sw > sm.cw && sm.h < 60, 'one strip of moves: ' + JSON.stringify(sm));
  assert.ok(!(await page.evaluate(() => document.documentElement.scrollWidth > window.innerWidth)), 'no horizontal overflow with the strip');
  await page.screenshot({ path: OUT + '/phone-page.png', fullPage: true });
}, PHONE);

part('layouts', async ({ open }) => {
  // A 720 px pane (two columns), phones, and the dark theme, with nothing wider than the screen
  for (const [name, view] of [['pane', { viewport: { width: 720, height: 900 } }], ['phone', PHONE], ['narrow', { ...PHONE, viewport: { width: 320, height: 700 } }],
                              ['dark', { colorScheme: 'dark' }]]) {
    const p = await open(view);
    await start(p);
    await waitYourMove(p);
    await p.screenshot({ path: `${OUT}/${name}.png`, fullPage: name !== 'pane' });
    assert.ok(!(await p.evaluate(() => document.documentElement.scrollWidth > window.innerWidth)), `no horizontal overflow: ${name}`);
  }
});

(async () => {
  const browser = await chromium.launch({ channel: process.env.TEKO_BROWSER });
  const failed = [];
  async function run({ name, run, view }) {
    const t0 = Date.now(), errors = [], contexts = [];
    const open = async (v = {}, watch = true) => {  // a page of its own, with its errors watched
      const c = await browser.newContext({ viewport: { width: 1280, height: 900 }, deviceScaleFactor: 1, ...v });
      contexts.push(c);
      const p = await c.newPage();
      if (!watch) return p;
      p.on('pageerror', (e) => errors.push(`page error: ${e.message}`));
      p.on('console', (m) => { if (m.type() === 'error') errors.push(`console: ${m.text()}`); });
      return p;
    };
    try {
      await run({ page: await open(view), open });
      assert.deepStrictEqual(errors, []);
      console.log(`ok    ${name} (${((Date.now() - t0) / 1000).toFixed(1)} s)`);
    } catch (e) {
      failed.push(name);
      console.error(`FAIL  ${name}: ${e.message}${errors.length ? '\n' + errors.join('\n') : ''}`);
      await contexts[0].pages()[0].screenshot({ path: `${OUT}/failed-${name.replace(/\W+/g, '-')}.png` }).catch(() => {});
    }
    for (const c of contexts) await c.close();
  }
  // Each page's engine keeps one processor core busy, so one core stays free
  const queue = parts.filter((p) => p.name.includes(ONLY)), at = Math.max(1, Math.min(4, os.cpus().length - 1));
  await Promise.all(Array.from({ length: at }, async () => { while (queue.length) await run(queue.shift()); }));
  await browser.close();
  console.log(failed.length ? `UI TEST FAILED: ${failed.join(', ')}` : `UI test passed; screenshots in ${OUT}`);
  process.exit(failed.length ? 1 : 0);
})();
