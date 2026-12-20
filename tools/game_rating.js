// Measures the accuracy that the game review gives TekoEngine at known
// strengths, for the review's estimated game rating (RATING_TABLE in
// web/review-core.js; docs/RESULTS.md, section 8).
//
// Plays games between two TekoEngine instances at the same UCI_Elo (the
// browser build, as on the page, with its book off), reviews each game the way
// the page does, and appends one JSON line per game to the output file:
//   {elo, plies, status, accW, accB, moves, review}
// (`review` holds the analysis of every position, so that the accuracies can be
// worked out again if the rating rules change.)
// With --human, the games are played at human-like levels instead (teko_think's
// `human`, the page's chess.com-feel strengths), and --counts prints how often
// each level's moves are rated blunders, mistakes, misses and inaccuracies.
//
//   web/build.sh
//   node tools/game_rating.js --elos 400,1200,2000 --games 12 --out runs/rating/a.jsonl
//   node tools/game_rating.js --table runs/rating/*.jsonl     (prints the table)
//   node tools/game_rating.js --human -25,16 --games 12 --out runs/feel/a.jsonl
//   node tools/game_rating.js --counts runs/feel/*.jsonl
const fs = require('fs');
const path = require('path');

const WEB = path.join(__dirname, '..', 'web');
const R = require(path.join(WEB, 'review-core.js'));
const OPENINGS = require(path.join(WEB, 'openings.js'));

function arg(name, fallback) {
  const i = process.argv.indexOf('--' + name);
  return i > 0 ? process.argv[i + 1] : fallback;
}

// The table: mean accuracy per Elo, made non-decreasing (pooling neighbours
// that are out of order), as [accuracy, elo] pairs.
function table(files) {
  const by = new Map();
  for (const f of files) {
    for (const line of fs.readFileSync(f, 'utf8').split('\n')) {
      if (!line.trim()) continue;
      const g = JSON.parse(line);
      if (g.elo === undefined) continue;  // a game at a human-like level
      if (!by.has(g.elo)) by.set(g.elo, []);
      const acc = g.review ? R.rateGame(g.review, g.moves, OPENINGS).acc : { w: g.accW, b: g.accB };  // with today's rules
      for (const a of [acc.w, acc.b]) if (a !== null) by.get(g.elo).push(a);
    }
  }
  const rows = [...by.entries()].sort((a, b) => a[0] - b[0]).map(([elo, xs]) => {
    const m = xs.reduce((s, x) => s + x, 0) / xs.length;
    const sd = Math.sqrt(xs.reduce((s, x) => s + (x - m) * (x - m), 0) / Math.max(1, xs.length - 1));
    return { elo, n: xs.length, mean: m, sd };
  });
  console.log('Elo   samples  mean accuracy  sd');
  for (const r of rows) console.log(`${String(r.elo).padStart(4)}  ${String(r.n).padStart(7)}  ${r.mean.toFixed(1).padStart(13)}  ${r.sd.toFixed(1)}`);
  // Pool adjacent violators so that accuracy rises with Elo
  const blocks = rows.map((r) => ({ elos: [r.elo], sum: r.mean * r.n, n: r.n }));
  for (let i = 0; i < blocks.length - 1;) {
    if (blocks[i].sum / blocks[i].n > blocks[i + 1].sum / blocks[i + 1].n) {
      const b = blocks[i + 1];
      blocks[i] = { elos: blocks[i].elos.concat(b.elos), sum: blocks[i].sum + b.sum, n: blocks[i].n + b.n };
      blocks.splice(i + 1, 1);
      if (i > 0) i--;
    } else i++;
  }
  const pairs = blocks.map((b) => [Math.round((b.sum / b.n) * 10) / 10, Math.round(b.elos.reduce((s, e) => s + e, 0) / b.elos.length)]);
  console.log('\nRATING_TABLE = ' + JSON.stringify(pairs));
}

// Per strength: games, mean accuracy, and the moves rated blunder, mistake,
// miss and inaccuracy per player per game (both sides of each game count).
function counts(files) {
  const by = new Map();
  for (const f of files) {
    for (const line of fs.readFileSync(f, 'utf8').split('\n')) {
      if (!line.trim()) continue;
      const g = JSON.parse(line);
      const key = g.human !== undefined ? `human ${g.human}` : `elo ${g.elo}`;
      if (!by.has(key)) by.set(key, { games: 0, players: 0, acc: 0, blunder: 0, mistake: 0, miss: 0, inaccuracy: 0, anyBlunder: 0, plies: 0 });
      const t = by.get(key), r = R.rateGame(g.review, g.moves, OPENINGS);
      t.games++;
      t.plies += g.plies;
      for (const white of [true, false]) {
        const mine = r.grades.filter((x) => x && x.white === white);
        t.players++;
        t.acc += white ? r.acc.w : r.acc.b;
        for (const x of mine) if (x.g in t) t[x.g]++;
        if (mine.some((x) => x.g === 'blunder')) t.anyBlunder++;
      }
    }
  }
  const f1 = (x) => x.toFixed(1).padStart(6);
  console.log('strength    games  plies  accuracy  blunders  mistakes  misses  inaccuracies  (per player per game)  players with a blunder');
  const order = (k) => (k.startsWith('human') ? 1e4 : 0) + Number(k.split(' ')[1]);
  for (const [key, t] of [...by.entries()].sort((a, b) => order(a[0]) - order(b[0]))) {
    const per = (x) => f1(x / t.players);
    console.log(`${key.padEnd(10)}  ${String(t.games).padStart(5)}  ${String(Math.round(t.plies / t.games)).padStart(5)}  ${f1(t.acc / t.players).padStart(8)}  ${per(t.blunder).padStart(8)}  ${per(t.mistake).padStart(8)}  ${per(t.miss)}  ${per(t.inaccuracy).padStart(12)}  ${String(Math.round((100 * t.anyBlunder) / t.players)).padStart(30)}%`);
  }
}

async function play() {
  // The strengths: UCI_Elo values, or human-like levels with --human
  const human = arg('human', '');
  const sides = human ? human.split(',').map((h) => ({ human: +h })) : arg('elos', '1500').split(',').map((e) => ({ elo: +e }));
  const games = +arg('games', '12'), out = arg('out', 'runs/rating/games.jsonl'), maxPlies = +arg('max-plies', '200');
  fs.mkdirSync(path.dirname(out), { recursive: true });
  const M = await require(path.join(process.env.TEKO_DIST || path.join(WEB, 'dist'), 'teko.js'))({ wasmBinary: fs.readFileSync(path.join(process.env.TEKO_DIST || path.join(WEB, 'dist'), 'teko.wasm')) });
  M.cwrap('teko_init', 'string', [])();
  const newGame = M.cwrap('teko_new_game', null, []);
  const state = (m) => JSON.parse(M.cwrap('teko_state', 'string', ['string'])(m));
  const think = (m, side) => JSON.parse(M.cwrap('teko_think', 'string', ['string', 'number', 'number', 'number', 'number', 'number'])(m, 3000, 0, 1, side.elo || 0, side.human === undefined ? -100 : side.human));
  const BOOK = require(path.join(process.env.TEKO_DIST || path.join(WEB, 'dist'), 'human-book.js'));  // the human levels' openings
  const analyse = (m) => JSON.parse(M.cwrap('teko_analyse', 'string', ['string', 'number', 'number'])(m, R.REVIEW.nodes, R.REVIEW.lines));

  for (const side of sides) {
    const name = side.human !== undefined ? `Human level ${side.human}` : `Elo ${side.elo}`;
    for (let g = 0; g < games; g++) {
      const t0 = Date.now();
      newGame();
      const moves = [];
      let st = state('');
      while (st.status === 'playing' && moves.length < maxPlies) {
        const book = side.human !== undefined ? BOOK.pick(moves, side.human) : null;
        moves.push(book || think(moves.join(' '), side).best);
        st = state(moves.join(' '));
      }
      newGame();
      const plies = [];
      for (let k = 0; k <= moves.length; k++) {
        if (k === moves.length && st.status !== 'playing') { plies.push(R.endPly(st.turn, st.legal.length, st.status)); break; }
        plies.push(R.plyFromAnalysis(analyse(moves.slice(0, k).join(' '))));
      }
      const r = R.rateGame(plies, moves, OPENINGS);
      fs.appendFileSync(out, JSON.stringify({ ...side, plies: moves.length, status: st.status, accW: r.acc.w, accB: r.acc.b, moves, review: plies }) + '\n');
      console.log(`${name} game ${g + 1}/${games}: ${moves.length} plies, ${st.status}, accuracy ${r.acc.w.toFixed(1)} / ${r.acc.b.toFixed(1)} (${Math.round((Date.now() - t0) / 1000)} s)`);
    }
  }
}

if (process.argv.includes('--table')) table(process.argv.slice(process.argv.indexOf('--table') + 1));
else if (process.argv.includes('--counts')) counts(process.argv.slice(process.argv.indexOf('--counts') + 1));
else play();
