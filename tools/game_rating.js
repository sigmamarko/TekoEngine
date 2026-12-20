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
//
//   web/build.sh
//   node tools/game_rating.js --elos 400,1200,2000 --games 12 --out runs/rating/a.jsonl
//   node tools/game_rating.js --table runs/rating/*.jsonl     (prints the table)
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

async function play() {
  const elos = arg('elos', '1500').split(',').map(Number);
  const games = +arg('games', '12'), out = arg('out', 'runs/rating/games.jsonl'), maxPlies = +arg('max-plies', '200');
  fs.mkdirSync(path.dirname(out), { recursive: true });
  const M = await require(path.join(process.env.TEKO_DIST || path.join(WEB, 'dist'), 'teko.js'))({ wasmBinary: fs.readFileSync(path.join(process.env.TEKO_DIST || path.join(WEB, 'dist'), 'teko.wasm')) });
  M.cwrap('teko_init', 'string', [])();
  const newGame = M.cwrap('teko_new_game', null, []);
  const state = (m) => JSON.parse(M.cwrap('teko_state', 'string', ['string'])(m));
  const think = (m, elo) => JSON.parse(M.cwrap('teko_think', 'string', ['string', 'number', 'number', 'number', 'number'])(m, 3000, 0, 1, elo));
  const analyse = (m) => JSON.parse(M.cwrap('teko_analyse', 'string', ['string', 'number', 'number'])(m, R.REVIEW.nodes, R.REVIEW.lines));

  for (const elo of elos) {
    for (let g = 0; g < games; g++) {
      const t0 = Date.now();
      newGame();
      const moves = [];
      let st = state('');
      while (st.status === 'playing' && moves.length < maxPlies) {
        moves.push(think(moves.join(' '), elo).best);
        st = state(moves.join(' '));
      }
      newGame();
      const plies = [];
      for (let k = 0; k <= moves.length; k++) {
        if (k === moves.length && st.status !== 'playing') { plies.push(R.endPly(st.turn, st.legal.length, st.status)); break; }
        plies.push(R.plyFromAnalysis(analyse(moves.slice(0, k).join(' '))));
      }
      const r = R.rateGame(plies, moves, OPENINGS);
      fs.appendFileSync(out, JSON.stringify({ elo, plies: moves.length, status: st.status, accW: r.acc.w, accB: r.acc.b, moves, review: plies }) + '\n');
      console.log(`Elo ${elo} game ${g + 1}/${games}: ${moves.length} plies, ${st.status}, accuracy ${r.acc.w.toFixed(1)} / ${r.acc.b.toFixed(1)} (${Math.round((Date.now() - t0) / 1000)} s)`);
    }
  }
}

if (process.argv.includes('--table')) table(process.argv.slice(process.argv.indexOf('--table') + 1));
else play();
