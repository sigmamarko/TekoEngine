// Headless test of the WebAssembly build, after web/build.sh: node tests/web/test_node.js
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

const assert = require('assert');
const fs = require('fs');
const path = require('path');

const WEB = path.join(__dirname, '..', '..', 'web');
const createTeko = require(path.join(WEB, 'dist', 'engine', 'teko.js'));

// Hand over the wasm bytes directly: this Emscripten version would otherwise
// try Node's fetch() on a file path.
const wasmBinary = fs.readFileSync(path.join(WEB, 'dist', 'engine', 'teko.wasm'));

createTeko({ wasmBinary }).then((M) => {
 try {
  const init = M.cwrap('teko_init', 'string', []);
  const state = (moves) => JSON.parse(M.cwrap('teko_state', 'string', ['string'])(moves));
  const think = (moves, ms, depth, def, elo = 0, human = -100) =>
    JSON.parse(M.cwrap('teko_think', 'string', ['string', 'number', 'number', 'number', 'number', 'number'])(moves, ms, depth, def, elo, human));

  console.log('engine:', init());

  // Start position: 20 legal moves, white to move, nothing special
  let s = state('');
  assert.strictEqual(s.ok, true);
  assert.strictEqual(s.legal.length, 20);
  assert.strictEqual(s.turn, 'w');
  assert.strictEqual(s.status, 'playing');

  // SAN history, castling and disambiguation
  s = state('g1f3 g8f6 b1c3 b8c6 e2e4 e7e5 f1c4 f8c5 e1g1');
  assert.deepStrictEqual(s.history, ['Nf3', 'Nf6', 'Nc3', 'Nc6', 'e4', 'e5', 'Bc4', 'Bc5', 'O-O']);
  s = state('d2d4 d7d5 g1f3 g8f6');  // both knights can go to d2
  assert.ok(s.legal.some((m) => m.san === 'Nbd2') && s.legal.some((m) => m.san === 'Nfd2'), 'file disambiguation');

  // Illegal input is rejected
  assert.strictEqual(state('e2e5').ok, false);

  // Mate in one is found and reported
  const scholar = 'e2e4 e7e5 f1c4 b8c6 d1h5 g8f6';
  const t = think(scholar, 0, 4, 1);
  assert.strictEqual(t.best, 'h5f7');
  assert.strictEqual(t.san, 'Qxf7#');
  assert.strictEqual(t.mate, 1);

  // Game end detection
  assert.strictEqual(state(scholar + ' h5f7').status, 'checkmate');
  assert.strictEqual(state('g1f3 g8f6 f3g1 f6g8 g1f3 g8f6 f3g1 f6g8').status, 'threefold');

  // The book answers the opening instantly
  const b = think('', 1000, 0, 1);
  assert.strictEqual(b.book, true);

  // Game review analysis: neutral, ignores the book, stops after a node budget
  const analyse = (moves, nodes, lines = 1) =>
    JSON.parse(M.cwrap('teko_analyse', 'string', ['string', 'number', 'number'])(moves, nodes, lines));
  const newGame = M.cwrap('teko_new_game', null, []);
  let a = analyse('', 50000);
  assert.strictEqual(a.ok, true);
  assert.strictEqual(a.turn, 'w');
  assert.strictEqual(a.legal, 20);
  assert.strictEqual(a.terminal, '');
  assert.strictEqual(a.inBook, true);
  assert.ok(a.book.includes('d2d4'), 'the book knows 1.d4: ' + a.book.join(' '));
  assert.ok(state('').legal.some((m) => m.uci === a.best), 'the best move is legal');
  assert.ok(a.depth >= 6, 'analyses deep enough: depth ' + a.depth);
  assert.ok(a.nodes >= 50000 && a.nodes < 51000, 'stops at the node budget: ' + a.nodes);
  a = analyse(scholar, 50000);
  assert.strictEqual(a.best, 'h5f7');
  assert.strictEqual(a.mate, 1);
  assert.strictEqual(a.inBook, false);
  a = analyse(scholar + ' h5f7', 50000);
  assert.strictEqual(a.terminal, 'checkmate');
  assert.strictEqual(a.legal, 0);
  assert.strictEqual(analyse('e2e5', 50000).ok, false);
  newGame();
  const first = analyse('e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6', 100000);
  newGame();
  const again = analyse('e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6', 100000);
  assert.deepStrictEqual(again, first, 'the same analysis from a cleared hash table');
  assert.ok(first.pvUci.length === first.pv.length && first.pvUci[0] === first.best, 'the line in UCI too');

  // Several lines: different first moves, best first, each with its line
  const top3 = analyse('e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6', 150000, 3);
  const rank = (l) => (l.mate > 0 ? 1e5 - l.mate : l.mate < 0 ? -1e5 - l.mate : l.score);
  assert.strictEqual(top3.lines.length, 3);
  assert.strictEqual(new Set(top3.lines.map((l) => l.best)).size, 3, 'three different moves');
  assert.ok(rank(top3.lines[0]) >= rank(top3.lines[1]) && rank(top3.lines[1]) >= rank(top3.lines[2]), 'best line first');
  assert.strictEqual(top3.best, top3.lines[0].best);
  assert.ok(top3.lines.every((l) => l.pvUci.length === l.pv.length && l.pvUci[0] === l.best), 'every line in UCI');
  console.log('top 3:', top3.lines.map((l) => `${l.san} ${l.mate ? '#' + l.mate : l.score}`).join(' | '));

  // A limited strength: no book, a small node budget, varied moves
  const weak = [];
  for (let i = 0; i < 12; i++) weak.push(think('', 3000, 0, 1, 800));
  assert.ok(weak.every((w) => w.ok && !w.book && w.nodes < 20000), 'quick, book-free searches at 800 Elo');
  assert.ok(weak.every((w) => state('').legal.some((m) => m.uci === w.best)), 'legal moves at 800 Elo');
  assert.ok(new Set(weak.map((w) => w.best)).size >= 3, 'varied moves at 800 Elo: ' + weak.map((w) => w.san).join(' '));
  assert.strictEqual(think('', 1000, 0, 1, 0).book, true, 'full strength still uses the book');

  // The human-like move choice ("chess.com feel"): the lowest level goes by
  // appearances and sometimes leaves its attacked queen; the top level does not
  const queenHit = 'e2e4 d7d5 e4d5 d8d5 b1c3';
  const low = [], high = [];  // level 0 leaves it about a quarter of the time, so 40 tries all but always show it
  for (let i = 0; i < 40; i++) low.push(think(queenHit, 3000, 0, 1, 0, 0));
  for (let i = 0; i < 16; i++) high.push(think(queenHit, 3000, 0, 1, 0, 100));
  const legalHere = state(queenHit).legal.map((m) => m.uci);
  assert.ok(low.concat(high).every((r) => r.ok && !r.book && legalHere.includes(r.best)), 'legal, book-free human-like moves');
  assert.ok(low.some((r) => !r.best.startsWith('d5')), 'level 0 sometimes leaves its queen: ' + low.map((r) => r.san).join(' '));
  assert.ok(high.every((r) => r.best.startsWith('d5')), 'level 100 saves its queen: ' + high.map((r) => r.san).join(' '));
  assert.strictEqual(think(scholar, 3000, 0, 1, 0, 100).best, 'h5f7', 'level 100 mates in one');
  // Against a lone king it plays to mate (here against the engine's best defence)
  const lone = ('h2h4 g7g5 h4g5 d7d5 h1h7 a7a5 h7h8 c8h3 h8h3 f8h6 h3h6 f7f5 h6h5 b8c6 h5h4 e7e5 h4g4 b7b5 e2e4 d8d7 ' +
                'f1b5 d7d6 b5c6 e8e7 c6a8 g8h6 g5h6 d5d4 e4f5 d6c5 g4d4 c5c4 d4c4 e7f6 c4c7 f6g5 c7a7 a5a4 a7a4 g5f6 ' +
                'g2g4 e5e4 a4e4 f6g5').split(' ');
  let st = state(lone.join(' '));
  while (st.status === 'playing' && lone.length < 44 + 40) {
    lone.push(st.turn === 'w' ? think(lone.join(' '), 3000, 0, 1, 0, 16).best : think(lone.join(' '), 0, 4, 1).best);
    st = state(lone.join(' '));
  }
  assert.strictEqual(st.status, 'checkmate', `level 16 mates a lone king (${(lone.length - 44 + 1) >> 1} moves)`);
  console.log(`level 16 mated a lone king in ${(lone.length - 44 + 1) >> 1} moves`);

  // The human opening book (chess.com-feel strengths): every line is legal,
  // picks follow the weights and stop at the level's depth, transpositions meet
  const BOOK = require(path.join(WEB, 'page', 'shared', 'human-book.js'));
  const bookLines = BOOK.lines();
  assert.ok(bookLines.length >= 150, 'the human book has its lines: ' + bookLines.length);
  for (const line of bookLines) assert.ok(state(line.join(' ')).ok, 'a legal book line: ' + line.join(' '));
  const firsts = {};
  for (let i = 0; i < 4000; i++) { const m = BOOK.pick([], 30); firsts[m] = (firsts[m] || 0) + 1; }
  assert.ok(firsts.e2e4 > 2000 && firsts.e2e4 < 2400 && firsts.d2d4 > 1000 && firsts.d2d4 < 1400, 'first moves follow the weights: ' + JSON.stringify(firsts));
  assert.strictEqual(BOOK.pick(['e2e4', 'e7e5'], -14), null, 'the weakest level leaves the book after 2 plies');
  assert.ok(BOOK.pick(['e2e4', 'e7e5'], 30) !== null, 'a club level stays in it longer');
  assert.strictEqual(BOOK.pick(['a2a3'], 50), null, 'out of book after an odd move');
  assert.ok(BOOK.moves(['e2e4', 'b8c6', 'g1f3', 'e7e5']).some(([m]) => m === 'f1c4'), 'transpositions meet (1.e4 Nc6 2.Nf3 e5)');
  console.log(`human book: ${bookLines.length} lines, ${BOOK.size()} positions; first moves ${JSON.stringify(firsts)}`);

  // The review's tactics and threats: a fork, a pin, a hanging piece and a
  // back-rank mate on built boards; the threat after 3.Qh5 is Qxf7#
  const R = require(path.join(WEB, 'page', 'shared', 'review-core.js'));
  const board = (fen) => { const x = new Array(64).fill(null); fen.split('/').forEach((row, i) => { let f = 0; for (const ch of row) { if (ch >= '1' && ch <= '8') f += +ch; else x[(7 - i) * 8 + f++] = ch; } }); return x; };
  const at = (sq) => 'abcdefgh'.indexOf(sq[0]) + 8 * (+sq[1] - 1);
  assert.deepStrictEqual(R.forkBy(board('r3k3/2N5/8/8/8/8/8/4K3'), at('c7')), ['k', 'r'], 'a knight fork of king and rook');
  assert.strictEqual(R.forkBy(board('r3k3/8/2N5/8/8/8/8/4K3'), at('c6')), null, 'no fork');
  assert.deepStrictEqual(R.pinBy(board('4k3/8/2n5/1B6/8/8/8/4K3'), at('b5')), { front: 'n', behind: 'k' }, 'a pin to the king');
  assert.strictEqual(R.hanging(board('4k3/8/8/4n3/3P4/8/8/4K3'), at('e5')), true, 'a knight attacked by a pawn');
  assert.strictEqual(R.hanging(board('4k3/8/5p2/4n3/8/8/8/4K3'), at('e5')), false, 'a knight nobody attacks');
  assert.strictEqual(R.backRank(board('6k1/5ppp/8/8/8/8/8/4R1K1'), 'e1e8'), true, 'a back-rank mate');
  const threat = JSON.parse(M.cwrap('teko_threat', 'string', ['string', 'number'])('e2e4 e7e5 f1c4 b8c6 d1h5', 100000));
  assert.strictEqual(threat.best, 'h5f7', 'the threat after 3.Qh5 is Qxf7#: ' + JSON.stringify(threat));
  assert.strictEqual(JSON.parse(M.cwrap('teko_threat', 'string', ['string', 'number'])('e2e4 f7f6 d1h5', 100000)).none, true, 'no threat to find in check');
  for (const [d, t] of Object.entries(R.RATING_TABLES)) {
    assert.ok(t.every((row, i) => !i || (row[0] > t[i - 1][0] && row[1] > t[i - 1][1])), 'the ' + d + ' rating table rises');
  }

  // The page asks for every script in js/ at once, so that they load side by side
  const html = fs.readFileSync(path.join(WEB, 'page', 'index.html'), 'utf8');
  const preloads = [...html.matchAll(/<link rel="modulepreload" href="js\/([^"]+)">/g)].map((x) => x[1]);
  assert.deepStrictEqual([...preloads, 'main.js'].sort(), fs.readdirSync(path.join(WEB, 'page', 'js')).sort(), 'index.html preloads every script');
  // in an order in which each one needs only those before it
  [...preloads, 'main.js'].forEach((name, k, all) => {
    const needs = [...fs.readFileSync(path.join(WEB, 'page', 'js', name), 'utf8').matchAll(/from '\.\/([^']+)'/g)].map((x) => x[1]);
    for (const n of needs) assert.ok(all.indexOf(n) >= 0 && all.indexOf(n) < k, `${name} needs ${n}, which comes later`);
  });
  // and its icon is the sign that the page draws
  const icon = fs.readFileSync(path.join(WEB, 'page', 'icon.svg'), 'utf8').match(/<path .*(?=<\/svg>)/)[0];
  assert.ok(html.includes(icon), 'icon.svg shows the sign in index.html');

  // A timed search from a middlegame position
  const mid = 'e2e4 c7c5 g1f3 d7d6 d2d4 c5d4 f3d4 g8f6 b1c3 a7a6';
  const t0 = Date.now();
  const r = think(mid, 1000, 0, 1);
  const ms = Date.now() - t0;
  assert.ok(r.ok && r.depth >= 8, 'searches reasonably deep');
  assert.ok(ms < 1600, 'respects the time limit');
  console.log(`1 s search: depth ${r.depth}, ${r.nodes} nodes (${Math.round(r.nodes / ms)}k nps), ${r.san}, pv ${r.pv.join(' ')}`);
  console.log('all tests passed');
 } catch (e) {
  console.error('TEST FAILURE:', e && e.message ? e.message : e);
  process.exitCode = 1;
 }
});
