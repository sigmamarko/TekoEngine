// Makes the project's pictures from the page itself, so that they show what is
// really there:
//   web/page/icon.png      the sign, for a phone's home screen
//   web/page/preview.jpg   what a shared link shows
//   docs/images/*.png      the pictures in the README
//
//   web/build.sh && node tools/make_images.js
// Needs Playwright with Chromium (npm install playwright && npx playwright install chromium).
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

const { chromium } = require('playwright');
const fs = require('fs');
const http = require('http');
const path = require('path');

const ROOT = path.join(__dirname, '..'), PAGE = path.join(ROOT, 'web', 'page'), DIST = path.join(ROOT, 'web', 'dist'), DOCS = path.join(ROOT, 'docs', 'images');
const TYPES = { '.html': 'text/html', '.js': 'text/javascript', '.css': 'text/css', '.svg': 'image/svg+xml', '.wasm': 'application/wasm' };

// Reshevsky - Petrosian, Zurich 1953, up to 25...Re6: the most famous defensive move there is
const PETROSIAN = `d2d4 g8f6 c2c4 e7e6 b1c3 f8b4 e2e3 e8g8 f1d3 d7d5 g1f3 c7c5 e1g1 b8c6 a2a3 b4c3 b2c3 b7b6 c4d5 e6d5 c1b2 c5c4 d3c2
  c8g4 d1e1 f6e4 f3d2 e4d2 e1d2 g4h5 f2f3 h5g6 e3e4 d8d7 a1e1 d5e4 f3e4 f8e8 d2f4 b6b5 c2d1 e8e7 d1g4 d7e8 e4e5 a7a5 e1e3 a8d8 f1e1 e7e6`.split(/\s+/);
// Two games against TekoEngine at Club strength: one lost, one going on
const LOST = `e2e4 e7e5 g1f3 b8c6 f1c4 g8f6 f3g5 d7d5 e4d5 f6d5 g5f7 e8f7 d1f3 f7e6 b1c3 c6b4 e1g1 c7c6 d2d4 e6d7 d4e5 d7c7 a2a3 b4c2 a1a2
  c2d4 f3d3 c8f5 d3d1 d4b3 c4b3 d5c3 b2c3 d8d1 b3d1 f8c5 c1g5 a8e8 f1e1 h7h6 g5h4 g7g5 h4g3 h8f8`.split(/\s+/);
const GOING_ON = `e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6 f1e2 e7e5 d4b3 f8e7 e1g1 e8g8 c1e3 c8e6 f2f4 e5f4`.split(/\s+/);

const serve = () => new Promise((ok) => {
  const s = http.createServer((q, r) => {
    const file = path.join(DIST, path.normalize(decodeURIComponent(new URL(q.url, 'http://x').pathname)));
    fs.readFile(file, (e, data) => { r.writeHead(e ? 404 : 200, { 'Content-Type': TYPES[path.extname(file)] || 'application/octet-stream' }); r.end(data); });
  }).listen(0, '127.0.0.1', () => ok(s));
});

(async () => {
  const server = await serve(), origin = `http://127.0.0.1:${server.address().port}`, browser = await chromium.launch();
  fs.mkdirSync(DOCS, { recursive: true });
  // The page with a saved game, once its engine has answered and everything stands still
  const open = async (view, saved) => {
    const p = await (await browser.newContext({ deviceScaleFactor: 2, colorScheme: 'light', reducedMotion: 'reduce', ...view })).newPage();
    await p.addInitScript((s) => { if (!localStorage['teko-play-v1']) localStorage['teko-play-v1'] = JSON.stringify(s); }, { color: 'w', cf: 1200, reviewDepth: 'quick', ...saved });
    await p.goto(origin + '/index.html');
    await p.waitForFunction(() => document.fonts.status === 'loaded' && !document.querySelector('.late, .typing') &&
                                  !/^(Starting|Thinking)/.test(document.getElementById('status').textContent), null, { timeout: 60000 });
    return p;
  };
  const picture = async (width, height, body, file) => {  // a page of its own, drawn from HTML
    const p = await (await browser.newContext({ viewport: { width, height } })).newPage();
    await p.setContent(`<!DOCTYPE html><style>${fs.readFileSync(path.join(PAGE, 'fonts.css'), 'utf8')}*{margin:0;box-sizing:border-box}</style>${body}`);
    await p.evaluate(() => document.fonts.ready);
    await p.screenshot({ path: file, ...(file.endsWith('.jpg') ? { quality: 92 } : {}) });
  };
  const sign = fs.readFileSync(path.join(PAGE, 'icon.svg'), 'utf8').replace(/<!--.*?-->\s*/s, '');

  const icon = picture(180, 180, `<body style="background:#1d533d;display:grid;place-items:center;height:100vh"><style>svg{width:132px;height:132px}</style>${sign}`,
                       path.join(PAGE, 'icon.png'));

  const preview = (async () => {
    const p = await open({ viewport: { width: 1000, height: 900 } }, { moves: PETROSIAN, evalWhite: { cp: 130 } });  // TekoEngine's own view of it
    const board = (await p.locator('#frame').screenshot()).toString('base64');
    await picture(1200, 630, `<body style="width:1200px;height:630px;display:flex;align-items:center;gap:60px;padding:0 60px 0 45px;color:#f4f6ee;font:26px/1.45 Inter;
        background:radial-gradient(900px 600px at 85% 0,#2a7152,transparent),linear-gradient(#1d533d,#123626)">
      <img src="data:image/png;base64,${board}" style="width:560px;flex:none;border-radius:14px;box-shadow:0 18px 40px #0007">
      <div><style>svg{width:92px;height:92px;margin:0 0 14px -10px;display:block}</style>${sign}
      <h1 style="font:800 64px/1.05 Archivo;letter-spacing:-.01em;font-stretch:125%">TekoEngine</h1>
      <p style="margin:22px 0 0;font-weight:600;font-size:31px;line-height:1.3;text-wrap:balance">The chess engine that plays not to lose</p>
      <p style="margin:16px 0 0;opacity:.85;text-wrap:balance">Play it free in your browser at any strength, then review your game.</p></div>`, path.join(PAGE, 'preview.jpg'));
  })();

  const lines = (p) => p.waitForFunction(() => document.querySelectorAll('#elines .eline').length === 3 && !/Thinking/.test(document.getElementById('elines').textContent), null, { timeout: 60000 });
  const review = (async () => {  // the review of the lost game, at its best move
    const p = await open({ viewport: { width: 1140, height: 1000 } }, { moves: LOST, resigned: 'w' });
    await p.click('#resReview');
    await p.waitForSelector('#grRetry', { timeout: 90000 });
    await p.locator('#moves .mv', { hasText: 'Nxf7' }).click();
    await lines(p);
    const end = await p.locator('#playCol .tools').boundingBox();
    await p.screenshot({ path: path.join(DOCS, 'review.png'), clip: { x: 0, y: 0, width: 1140, height: end.y + end.height + 22 } });
  })();

  const phone = (async () => {  // moves rated as they are played, on a phone
    const p = await open({ viewport: { width: 390, height: 800 }, isMobile: true, hasTouch: true }, { moves: GOING_ON, liveRate: true, evalWhite: { cp: 0 } });
    await p.waitForFunction((n) => document.querySelectorAll('#moves .mv .ri').length === n && !document.querySelector('.typing'), GOING_ON.length, { timeout: 60000 });
    const end = await p.locator('#movesCard').boundingBox();
    await p.screenshot({ path: path.join(DOCS, 'phone.png'), fullPage: true, clip: { x: 0, y: 0, width: 390, height: end.y + end.height + 10 } });
  })();

  await Promise.all([icon, preview, review, phone]);
  await browser.close();
  server.close();
  for (const f of [path.join(PAGE, 'icon.png'), path.join(PAGE, 'preview.jpg'), ...fs.readdirSync(DOCS).map((x) => path.join(DOCS, x))])
    console.log(path.relative(ROOT, f), Math.round(fs.statSync(f).size / 1024), 'KB');
})();
