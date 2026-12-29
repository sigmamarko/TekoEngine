// Measures the strength of the human-like move choice (teko_think's `human`
// level, 0-100), with its opening book (web/page/shared/human-book.js) as on the page, on
// the page's Real-feel scale: each level plays TekoEngine at
// a measured UCI_Elo (docs/RESULTS.md, section 7), or, below that scale's
// floor, the next stronger human level already measured. Two engine
// instances play, one per side, so they share no hash table. Games start from
// the initial position (the moves vary through the levels' randomness), with
// colours alternating; a game still going after 200 plies is adjudicated by a
// neutral analysis (a win at 5 pawns or more, otherwise a draw).
//
//   web/build.sh
//   node tools/human_feel.js --levels 100,70,40 --out runs/human/a.json
//   node tools/human_feel.js --levels 20,10,0 --known runs/human/a.json,... --out runs/human/low.json
// Each run writes {level: {elo, lo, hi, opponent, result}} as it goes.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

const fs = require('fs');
const path = require('path');

const DIST = process.env.TEKO_DIST || path.join(__dirname, '..', 'web', 'dist');  // TEKO_DIST: measure another build
const BOOK = require(path.join(DIST, 'shared', 'human-book.js'));
const arg = (name, fallback) => { const i = process.argv.indexOf('--' + name); return i > 0 ? process.argv[i + 1] : fallback; };
const REAL_MIN = 400, REAL_MAX = 3000;

async function engine() {
  const M = await require(path.join(DIST, 'engine', 'teko.js'))({ wasmBinary: fs.readFileSync(path.join(DIST, 'engine', 'teko.wasm')) });
  M.cwrap('teko_init', 'string', [])();
  return {
    newGame: M.cwrap('teko_new_game', null, []),
    state: (m) => JSON.parse(M.cwrap('teko_state', 'string', ['string'])(m)),
    think: (m, elo, human) => JSON.parse(M.cwrap('teko_think', 'string', ['string', 'number', 'number', 'number', 'number', 'number'])(m, 3000, 0, 1, elo, human)),
    analyse: (m) => JSON.parse(M.cwrap('teko_analyse', 'string', ['string', 'number', 'number'])(m, 200000, 1)),
  };
}

const eloDiff = (score) => -400 * Math.log10(1 / Math.min(Math.max(score, 1e-3), 1 - 1e-3) - 1);

// One game; returns the score of side A (1, 0.5 or 0).
function game(A, B, aWhite, sideA, sideB) {
  A.newGame();
  B.newGame();
  const moves = [];
  let st = A.state('');
  while (st.status === 'playing' && moves.length < 200) {
    const aToMove = (moves.length % 2 === 0) === aWhite;
    const [eng, side] = aToMove ? [A, sideA] : [B, sideB];
    const book = side.human !== undefined ? BOOK.pick(moves, side.human) : null;  // a human level opens from its book
    moves.push(book || eng.think(moves.join(' '), side.elo || 0, side.human === undefined ? -100 : side.human).best);
    st = A.state(moves.join(' '));
  }
  let whiteScore;
  if (st.status === 'checkmate') whiteScore = st.turn === 'w' ? 0 : 1;
  else if (st.status !== 'playing') whiteScore = 0.5;
  else {
    const a = A.analyse(moves.join(' ')), s = a.turn === 'w' ? 1 : -1;
    const cp = a.mate ? s * Math.sign(a.mate) * 10000 : s * a.score;
    whiteScore = cp >= 500 ? 1 : cp <= -500 ? 0 : 0.5;
  }
  return aWhite ? whiteScore : 1 - whiteScore;
}

function match(A, B, sideA, sideB, games) {
  let score = 0;
  const res = { w: 0, d: 0, l: 0 };
  for (let g = 0; g < games; g++) {
    const s = game(A, B, g % 2 === 0, sideA, sideB);
    score += s;
    if (s === 1) res.w++; else if (s === 0) res.l++; else res.d++;
  }
  const p = score / games, se = Math.sqrt(Math.max(p * (1 - p), 0.01) / games);
  return { score: p, diff: eloDiff(p), lo: eloDiff(p - 1.96 * se), hi: eloDiff(p + 1.96 * se), result: `+${res.w} =${res.d} -${res.l}` };
}

(async () => {
  const levels = arg('levels', '50').split(',').map(Number).sort((a, b) => b - a);
  const out = arg('out', 'runs/human/levels.json'), pilot = +arg('pilot', '10'), games = +arg('games', '40');
  const known = {};
  for (const f of (arg('known', '') || '').split(',').filter(Boolean)) Object.assign(known, JSON.parse(fs.readFileSync(f, 'utf8')));
  fs.mkdirSync(path.dirname(out), { recursive: true });
  const A = await engine(), B = await engine();
  const results = {};
  const opponent = (guess, level) => {
    if (guess >= REAL_MIN + 50) {
      const elo = Math.round(Math.min(Math.max(guess, REAL_MIN), REAL_MAX) / 50) * 50;
      return { side: { elo }, name: `real ${elo}`, elo };
    }
    // Below the Real-feel floor: the closest stronger human level measured
    const all = Object.assign({}, known, results);
    const ref = Object.keys(all).map(Number).filter((l) => l > level).sort((a, b) => a - b)[0];
    if (ref === undefined) return { side: { elo: REAL_MIN }, name: `real ${REAL_MIN}`, elo: REAL_MIN };
    return { side: { human: ref }, name: `human ${ref}`, elo: all[ref].elo };
  };
  for (const level of levels) {
    const t0 = Date.now();
    const all = Object.assign({}, known, results);
    const stronger = Object.keys(all).map(Number).filter((l) => l > level).sort((a, b) => a - b)[0];
    // Expected strength: about 25 Elo per level below the closest stronger level measured
    const guess = stronger !== undefined ? all[stronger].elo - 25 * (stronger - level) : 2400 - 25 * (100 - level);
    let o = opponent(guess, level);
    const p = match(A, B, { human: level }, o.side, pilot);
    const estimate = o.elo + Math.max(-400, Math.min(400, p.diff));
    o = opponent(estimate, level);
    const m = match(A, B, { human: level }, o.side, games);
    results[level] = { elo: o.elo + m.diff, lo: o.elo + m.lo, hi: o.elo + m.hi, opponent: o.name, result: m.result, score: m.score };
    fs.writeFileSync(out, JSON.stringify(results, null, 1));
    console.log(`human ${level}: ${results[level].elo.toFixed(0)} [${results[level].lo.toFixed(0)}, ${results[level].hi.toFixed(0)}] ` +
                `from ${m.result} against ${o.name} (pilot ${p.result} vs guess ${guess.toFixed(0)}; ${Math.round((Date.now() - t0) / 1000)} s)`);
  }
})();
