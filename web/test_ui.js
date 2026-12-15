// End-to-end test of the play page in a headless browser: moves by click and
// drag, take back, review, hint, PGN copy, resign, playing Black, castling and
// en passant in review, promotion, the game-over card, and phone, pane and
// dark layouts. Needs Playwright with Chromium:
//   npm install playwright && npx playwright install chromium
// Build the page, serve it, then run the test (screenshots go to the folder given):
//   web/build.sh
//   python3 -m http.server 8765 --bind 127.0.0.1 -d web/dist &
//   node web/test_ui.js /tmp/teko-shots
const { chromium } = require('playwright');
const assert = require('assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const ORIGIN = process.env.TEKO_ORIGIN || 'http://127.0.0.1:8765';
const URL = ORIGIN + '/index.html';
const OUT = process.argv[2] || fs.mkdtempSync(path.join(os.tmpdir(), 'teko-ui-'));
fs.mkdirSync(OUT, { recursive: true });

const sq = (page, name) => page.locator(`.sq[data-sq="${name}"]`);
const label = (page, name) => sq(page, name).getAttribute('aria-label');
const moveCount = (page) => page.locator('#moves .mv').count();
async function waitYourMove(page, timeout = 20000) {
  await page.waitForFunction(() => /^(Check! )?Your move/.test(document.getElementById('status').textContent), null, { timeout });
}
async function waitMoves(page, n, timeout = 20000) {
  await page.waitForFunction((k) => document.querySelectorAll('#moves .mv').length === k, n, { timeout });
}
async function restore(page, state) {
  await page.evaluate((s) => localStorage.setItem('teko-play-v1', JSON.stringify(s)), state);
  await page.reload();
}

(async () => {
  const browser = await chromium.launch();
  const errors = [];
  const watch = (p, tag) => {
    p.on('pageerror', (e) => errors.push(`${tag} pageerror: ${e.message}`));
    p.on('console', (m) => { if (m.type() === 'error') errors.push(`${tag} console: ${m.text()}`); });
  };
  const ctx = await browser.newContext({ viewport: { width: 1280, height: 900 }, deviceScaleFactor: 1 });
  await ctx.grantPermissions(['clipboard-read', 'clipboard-write'], { origin: ORIGIN });
  const page = await ctx.newPage();
  watch(page, 'desktop');

  // 1. Loads, engine starts, White to move, player bars
  await page.goto(URL);
  await waitYourMove(page);
  assert.strictEqual(await page.locator('.sq .pc:not(.gone)').count(), 32);
  assert.ok((await page.textContent('#pTop')).includes('TekoEngine'));
  assert.ok((await page.textContent('#pBottom')).includes('You'));
  await page.click('#levels [data-level=casual]');
  assert.strictEqual(await page.getAttribute('#levels [data-level=casual]', 'aria-checked'), 'true');
  assert.ok((await page.textContent('#lvlDesc')).includes('3 half-moves'));

  // 2. Click-to-move e2-e4; the engine replies
  await sq(page, 'e2').click();
  assert.strictEqual(await page.locator('.sq.tgt').count(), 2, 'two target dots for e2');
  await sq(page, 'e4').click();
  await waitMoves(page, 2);
  await waitYourMove(page);
  console.log('after 1.e4:', await page.textContent('#info'));

  // 3. Drag g1 to f3
  const a = await sq(page, 'g1').boundingBox(), b = await sq(page, 'f3').boundingBox();
  await page.mouse.move(a.x + a.width / 2, a.y + a.height / 2);
  await page.mouse.down();
  await page.mouse.move(a.x + a.width / 2 + 20, a.y + a.height / 2 - 20, { steps: 4 });
  await page.mouse.move(b.x + b.width / 2, b.y + b.height / 2, { steps: 8 });
  await page.mouse.up();
  await waitMoves(page, 4);
  await waitYourMove(page);

  // 4. Take back removes my move and the reply; 5. an illegal click does nothing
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

  // 6. Review: start position, step forward with the keyboard, click the board to return
  await page.click('#navFirst');
  assert.strictEqual(await page.textContent('#status'), 'Start position');
  assert.ok((await label(page, 'e2')).includes('white pawn'));
  assert.strictEqual(await label(page, 'e4'), 'e4');
  await page.keyboard.press('ArrowRight');
  assert.ok((await page.textContent('#status')).startsWith('Move 1. e4'));
  assert.ok((await label(page, 'e4')).includes('white pawn'));
  await sq(page, 'a3').click();
  await waitYourMove(page);

  // 7. Hint: an arrow and a suggestion
  await page.click('#hint');
  await page.waitForSelector('#arrows line', { state: 'attached', timeout: 15000 });
  assert.ok((await page.textContent('#info')).startsWith('Hint: '));
  console.log('hint:', await page.textContent('#info'));

  // 8. Play d2-d4 at Strong; copy the game as PGN
  await page.click('#levels [data-level=strong]');
  await sq(page, 'd2').click();
  await sq(page, 'd4').click();
  await waitMoves(page, 4);
  assert.strictEqual(await page.locator('#arrows line').count(), 0, 'the hint arrow goes after a move');
  await waitYourMove(page);
  await page.click('#copyPgn');
  await page.waitForSelector('#toast:not([hidden])');
  const pgn = await page.evaluate(() => navigator.clipboard.readText());
  assert.ok(/\[White "You"\]/.test(pgn) && /1\. e4 \S+ 2\. d4 \S+ \*/.test(pgn), 'PGN text: ' + pgn);
  await page.click('#levels [data-level=full]');
  await page.screenshot({ path: OUT + '/desktop.png' });
  console.log('desktop info:', await page.textContent('#info'), '|', await page.textContent('#pv'));

  // 9. Resign takes two clicks; the result card; take back resumes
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

  // 10. Play as Black: the engine opens, the board is flipped
  await page.click('#levels [data-level=casual]');
  await page.click('#asBlack');
  await page.click('#newGame');
  await waitMoves(page, 1);
  await waitYourMove(page);
  assert.strictEqual(await page.$eval('.sq:last-child', (el) => el.dataset.sq), 'a8', 'flipped board');
  assert.ok((await page.textContent('#pBottom')).includes('You'));

  // 11. Castling and en passant replay correctly in review mode
  await restore(page, { moves: ['e2e4', 'g8f6', 'e4e5', 'd7d5', 'e5d6', 'e7d6', 'g1f3', 'f8e7', 'f1e2', 'e8g8', 'e1g1', 'b8c6'],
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

  // 12. Promotion picker (restored game: White plays bxa8=N)
  await restore(page, { moves: ['a2a4', 'b7b5', 'a4b5', 'a7a6', 'b5a6', 'c8b7', 'a6b7', 'g8f6'], color: 'w', level: 'beginner', defensive: true, flipped: false });
  await waitYourMove(page);
  await sq(page, 'b7').click();
  await sq(page, 'a8').click();
  await page.waitForSelector('#promo:not([hidden])');
  await page.click('#picks button[aria-label=knight]');
  await waitMoves(page, 10);
  assert.ok((await page.locator('#moves .mv').nth(8).textContent()).startsWith('bxa8=N'));
  await waitYourMove(page);
  await page.click('#navPrev');
  assert.ok((await label(page, 'a8')).includes('white knight'), 'promoted knight in review');
  await page.click('#navLast');

  // 13. Game over card (restored: the player has just mated), See the board keeps it closed
  await restore(page, { moves: ['e2e4', 'e7e5', 'f1c4', 'b8c6', 'd1h5', 'g8f6', 'h5f7'], color: 'w', level: 'full', defensive: true, flipped: false });
  await page.waitForSelector('#result:not([hidden])', { timeout: 20000 });
  assert.strictEqual(await page.textContent('#resultTitle'), 'You win!');
  assert.strictEqual(await page.textContent('#resultText'), 'Checkmate on move 4.');
  await page.click('#view');
  await page.click('#flip');
  assert.ok(await page.$eval('#result', (el) => el.hidden), 'card stays closed after a re-render');
  await page.click('#flip');

  // 14. Layouts: 720 px pane (two columns), phones, dark theme
  const shoot = async (w, h, name, mobile) => {
    const c = await browser.newContext({ viewport: { width: w, height: h }, deviceScaleFactor: 1, isMobile: !!mobile, hasTouch: !!mobile });
    const p = await c.newPage();
    watch(p, name);
    await p.goto(URL);
    await waitYourMove(p);
    await p.screenshot({ path: `${OUT}/${name}.png`, fullPage: !!mobile });
    const overflow = await p.evaluate(() => document.documentElement.scrollWidth > window.innerWidth);
    assert.ok(!overflow, `no horizontal overflow at ${w}px`);
    await c.close();
  };
  await shoot(720, 900, 'pane');
  await shoot(390, 844, 'phone', true);
  await shoot(320, 700, 'narrow', true);
  await page.evaluate(() => { localStorage.removeItem('teko-play-v1'); });
  await page.reload();
  await page.evaluate(() => { document.documentElement.dataset.theme = 'dark'; });
  await waitYourMove(page);
  await page.screenshot({ path: OUT + '/dark.png', fullPage: true });

  assert.deepStrictEqual(errors, []);
  console.log('UI test passed; screenshots in ' + OUT);
  await browser.close();
})().catch((e) => { console.error('UI TEST FAILED:', e.message); process.exit(1); });
