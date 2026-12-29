// TekoEngine game review: move ratings, accuracy, game phases, an estimated
// game rating and plain-language explanations. Pure functions, shared by the
// page and the Node tools (tools/game_rating.js).
//
// Input: the game's moves in UCI and `plies`, one analysis per position
// (plies[k] is the position after k moves), with scores from White's side:
//   {turn, legal, book, inBook, best, san, cp, mate, pv, pvUci, second}
// where `second` = {cp, mate} is the second-best move's score, if any; the
// last position of a game decided on the board has `term` instead:
//   'checkmate' or 'draw'.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

(function (root) {
  'use strict';

  // ---- ratings ----
  // nag: the annotation symbol in the move list and the PGN; badge: on the board.
  const RATINGS = {
    brilliant: { name: 'Brilliant', word: 'a brilliant move', nag: '!!', badge: '!!' },
    great: { name: 'Great', word: 'a great move', nag: '!', badge: '!' },
    best: { name: 'Best', word: 'the best move', nag: '', badge: '✓' },
    excellent: { name: 'Excellent', word: 'an excellent move', nag: '', badge: '' },
    good: { name: 'Good', word: 'a good move', nag: '', badge: '' },
    book: { name: 'Book', word: 'a book move', nag: '', badge: '' },
    forced: { name: 'Only move', word: 'the only legal move', nag: '', badge: '' },
    inaccuracy: { name: 'Inaccuracy', word: 'an inaccuracy', nag: '?!', badge: '?!' },
    mistake: { name: 'Mistake', word: 'a mistake', nag: '?', badge: '?' },
    miss: { name: 'Miss', word: 'a missed chance', nag: '?', badge: '✗' },
    blunder: { name: 'Blunder', word: 'a blunder', nag: '??', badge: '??' },
  };
  const WEAK = ['inaccuracy', 'mistake', 'miss', 'blunder'];
  const KEY_MOMENTS = ['brilliant', 'great', 'mistake', 'miss', 'blunder'];
  const GOOD = ['brilliant', 'great', 'best', 'book', 'forced'];  // no loss counted

  // ---- positions ----
  const FILES = 'abcdefgh';
  const START = 'rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR';
  const VALUE = { p: 1, n: 3, b: 3, r: 5, q: 9, k: 0 };
  const sqIdx = (s) => FILES.indexOf(s[0]) + 8 * (+s[1] - 1);
  const isWhite = (p) => p === p.toUpperCase();
  function startBoard() {
    const b = new Array(64).fill(null);
    START.split('/').forEach((row, i) => {
      let f = 0;
      for (const ch of row) {
        if (ch >= '1' && ch <= '8') f += +ch;
        else b[(7 - i) * 8 + f++] = ch;
      }
    });
    return b;
  }
  // The board after a move in UCI (castling moves the rook, en passant takes the pawn).
  function applyMove(board, m) {
    const b = board.slice();
    const from = sqIdx(m.slice(0, 2)), to = sqIdx(m.slice(2, 4)), p = b[from];
    if (!p) return b;
    if ((p === 'K' || p === 'k') && Math.abs(to - from) === 2) {
      const rf = to > from ? from + 3 : from - 4, rt = to > from ? from + 1 : from - 1;
      b[rt] = b[rf];
      b[rf] = null;
    }
    if ((p === 'P' || p === 'p') && (to - from) % 8 !== 0 && !b[to]) b[to + (p === 'P' ? -8 : 8)] = null;
    b[to] = m.length > 4 ? (p === 'P' ? m[4].toUpperCase() : m[4]) : p;
    b[from] = null;
    return b;
  }
  // The board after every move (index 0: the start position).
  function replay(moves) {
    const boards = [startBoard()];
    for (const m of moves) boards.push(applyMove(boards[boards.length - 1], m));
    return boards;
  }
  // Material of one side in pawns, and by piece type.
  function material(board, white) {
    const count = { p: 0, n: 0, b: 0, r: 0, q: 0 };
    let total = 0;
    for (const p of board) {
      if (!p || isWhite(p) !== white || p.toLowerCase() === 'k') continue;
      count[p.toLowerCase()]++;
      total += VALUE[p.toLowerCase()];
    }
    return { total, count };
  }
  // A position key (squares a1-h8, then the side to move) as a 32-bit FNV-1a hash,
  // as in tools/make_openings.py.
  function positionHash(board, turn) {
    let h = 0x811c9dc5;
    const s = board.map((p) => p || '.').join('') + turn;
    for (let i = 0; i < s.length; i++) {
      h ^= s.charCodeAt(i);
      h = Math.imul(h, 0x01000193) >>> 0;
    }
    return h.toString(16).padStart(8, '0');
  }

  // ---- winning chances and accuracy ----
  // Winning chances (0-100) for White from centipawns, the model lichess uses.
  const winChance = (cp) => 50 + 50 * (2 / (1 + Math.exp(-0.00368208 * Math.max(-2000, Math.min(2000, cp)))) - 1);
  const scoreChance = (s) => (s.mate ? (s.mate > 0 ? 100 : 0) : winChance(s.cp));
  const whiteChance = (p) => (p.term === 'checkmate' ? (p.turn === 'w' ? 0 : 100) : p.term === 'draw' ? 50 : scoreChance(p));
  const moveAccuracy = (loss) => Math.max(0, Math.min(100, 103.1668 * Math.exp(-0.04354 * loss) - 3.1669 + 1));
  // Accuracy of a set of moves: the mean of a volatility-weighted mean and a
  // harmonic mean of the move accuracies (the method lichess uses).
  function accuracyOf(list) {
    if (!list.length) return null;
    const weighted = list.reduce((s, [a, w]) => s + a * w, 0) / list.reduce((s, [, w]) => s + w, 0);
    const harmonic = list.length / list.reduce((s, [a]) => s + 1 / Math.max(a, 1), 0);
    return (weighted + harmonic) / 2;
  }

  // ---- the review ----
  // Rates every move. Returns {w, grades, acc, phases, opening} where grades[k]
  // (k = 1..n) is {g, loss, before, after, white, phase, sac, gain}.
  function rateGame(plies, moves, openings) {
    const n = moves.length, boards = replay(moves), w = plies.map(whiteChance);
    const theory = new Set(openings && openings.theory ? openings.theory.split(',') : []);
    const grades = [null];
    let inBook = true, phase = 0;
    for (let k = 1; k <= n; k++) {
      const prev = plies[k - 1], here = plies[k], move = moves[k - 1], white = k % 2 === 1;
      const turnHere = white ? 'b' : 'w';
      const before = white ? w[k - 1] : 100 - w[k - 1], after = white ? w[k] : 100 - w[k];
      let loss = Math.max(0, before - after);
      const second = prev.second ? (white ? scoreChance(prev.second) : 100 - scoreChance(prev.second)) : null;
      phase = Math.max(phase, phaseOf(boards[k - 1], k - 1));

      // Material: what the move and the opponent's best answer cost the mover
      // (4 plies, so the mover gets the last recapture), and what the best
      // line would have won (4 plies, so the opponent gets it).
      const sac = -materialChange(boards[k - 1], boardAfter(boards[k], here.pvUci, 4), white).net;
      const gain = materialChange(boards[k - 1], boardAfter(boards[k - 1], prev.pvUci, 4), white).net;

      let g;
      const isBest = move === prev.best;
      const book = inBook && (prev.book.includes(move) || here.inBook || theory.has(positionHash(boards[k], turnHere)));
      inBook = book;
      const lastCapture = k > 1 && boards[k - 2][sqIdx(moves[k - 2].slice(2, 4))];
      const recapture = k > 1 && lastCapture && moves[k - 2].slice(2, 4) === move.slice(2, 4);
      const hadMate = prev.mate && (white ? prev.mate > 0 : prev.mate < 0) && Math.abs(prev.mate) <= 3;
      const keepsMate = here.term === 'checkmate' || (here.mate && (white ? here.mate > 0 : here.mate < 0));
      const oppWeak = k > 1 && WEAK.includes(grades[k - 1].g);
      if (prev.legal === 1) g = 'forced';
      else if (book) g = 'book';
      else if ((isBest || loss < 2) && sac >= 2 && after >= 50 && before < 97) g = 'brilliant';
      else if (isBest && second !== null && before - second >= 20 && before >= 30 && before <= 97 && !recapture && !prev.check) g = 'great';
      else if (isBest || loss < 1) g = 'best';
      else if (hadMate && !keepsMate) g = 'miss';
      else if (loss < 4) g = 'excellent';
      else if (loss < 10) g = 'good';
      else if (oppWeak && before >= 70 && after >= 40) g = 'miss';
      else if (loss < 20) g = 'inaccuracy';
      else if (loss < 30) g = 'mistake';
      else g = 'blunder';
      if (GOOD.includes(g)) loss = 0;
      grades.push({ g, loss, before, after, white, phase, sac, gain });
    }

    // Accuracy per side and per game phase
    const size = Math.max(2, Math.min(8, Math.floor(n / 10)));
    const spread = (xs) => {
      const m = xs.reduce((a, b) => a + b, 0) / xs.length;
      return Math.sqrt(xs.reduce((a, b) => a + (b - m) * (b - m), 0) / xs.length);
    };
    const list = { w: [], b: [] }, byPhase = { w: [[], [], []], b: [[], [], []] };
    for (let k = 1; k <= n; k++) {
      const weight = Math.max(0.5, Math.min(12, spread(w.slice(Math.max(0, k - size), k + 1))));
      const x = grades[k], item = [moveAccuracy(x.loss), weight], side = x.white ? 'w' : 'b';
      list[side].push(item);
      byPhase[side][x.phase].push(item);
    }
    const acc = { w: accuracyOf(list.w), b: accuracyOf(list.b) };
    const phases = { w: byPhase.w.map(accuracyOf), b: byPhase.b.map(accuracyOf) };
    return { w, grades, acc, phases, opening: openingName(boards, openings) };
  }


  // Game phase of a position: 0 opening, 1 middlegame, 2 endgame. Endgame: at
  // most 6 pieces besides kings and pawns. Middlegame: at most 10 of them,
  // a thinned-out back rank, or move 12 reached (as lichess divides games).
  function phaseOf(board, ply) {
    let pieces = 0, backW = 0, backB = 0;
    for (let i = 0; i < 64; i++) {
      const p = board[i];
      if (!p) continue;
      const t = p.toLowerCase();
      if (t !== 'p' && t !== 'k') pieces++;
      if (i < 8 && isWhite(p) && t !== 'p') backW++;
      if (i >= 56 && !isWhite(p) && t !== 'p') backB++;
    }
    if (pieces <= 6) return 2;
    if (pieces <= 10 || backW < 4 || backB < 4 || ply >= 24) return 1;
    return 0;
  }

  // The name of the most specific known opening reached in the game, with a
  // few names of the classification tidied up.
  const TIDY = [[/^Uncommon King's Pawn Opening$/, "King's Pawn Opening"], [/Queens's/g, "Queen's"], [/^English$/, 'English Opening'],
                [/^Reti Opening$/, 'Réti Opening']];
  function openingName(boards, openings) {
    if (!openings || !openings.names) return '';
    let name = '';
    for (let k = 1; k < boards.length && k <= 40; k++) {
      const hit = openings.names[positionHash(boards[k], k % 2 ? 'b' : 'w')];
      if (hit) name = hit;
    }
    return TIDY.reduce((n, [re, to]) => n.replace(re, to), name);
  }

  // Rating of a phase from its accuracy, for the phase icons.
  const phaseRating = (a) => (a === null ? '' : a >= 90 ? 'best' : a >= 80 ? 'excellent' : a >= 70 ? 'good'
    : a >= 60 ? 'inaccuracy' : a >= 45 ? 'mistake' : 'blunder');

  // Estimated playing strength from a game's accuracy: average accuracy of
  // TekoEngine at known strengths, reviewed the same way (tools/game_rating.js;
  // docs/RESULTS.md, section 8). Interpolated linearly.
  const RATING_TABLE = [[69.6, 400], [73.5, 600], [78.5, 800], [82.5, 1100], [87.1, 1400], [89.7, 1600], [90.4, 1800],
                        [92.1, 2000], [92.3, 2200], [94.8, 2400], [95.3, 2600], [98.3, 2800], [98.7, 3000]];
  // One table per review depth (the page's Quick, Standard and Deep): the same
  // games reviewed deeper score a little lower (by 0.6 to 0.7 points on
  // average), so the Quick table is shifted by the change measured on pairs of
  // reviews of the same games (tools/game_rating.js --paired; section 8).
  const RATING_TABLES = {
    quick: RATING_TABLE,
    standard: [[69.3, 400], [73.1, 600], [78.1, 800], [82.0, 1100], [86.6, 1400], [89.1, 1600], [89.8, 1800],
               [91.4, 2000], [91.7, 2200], [94.1, 2400], [94.5, 2600], [97.5, 2800], [97.9, 3000]],
    deep: [[69.1, 400], [73.0, 600], [77.9, 800], [81.9, 1100], [86.5, 1400], [88.9, 1600], [89.7, 1800],
           [91.3, 2000], [91.6, 2200], [94.0, 2400], [94.4, 2600], [97.4, 2800], [97.8, 3000]],
  };
  function gameRating(acc, depth = 'quick') {
    if (acc === null) return null;
    const t = RATING_TABLES[depth] || RATING_TABLE;
    if (acc <= t[0][0]) return t[0][1];
    for (let i = 1; i < t.length; i++) {
      if (acc <= t[i][0]) {
        const [a0, e0] = t[i - 1], [a1, e1] = t[i];
        return Math.round((e0 + ((acc - a0) * (e1 - e0)) / (a1 - a0)) / 50) * 50;
      }
    }
    return t[t.length - 1][1];
  }

  // ---- explanations ----
  const PIECE = { q: 'the queen', r: 'a rook', b: 'a bishop', n: 'a knight' };
  // How one side's material changes from board x to board y, relative to the
  // opponent's: net (in pawns, positive = gained) and in words ("a knight",
  // "the exchange", "two pawns").
  function materialChange(x, y, white) {
    const s0 = material(x, white), s1 = material(y, white), o0 = material(x, !white), o1 = material(y, !white);
    const d = {};  // pieces of each type the side won (+) or lost (-), relative to the opponent
    for (const t of ['q', 'r', 'b', 'n', 'p']) d[t] = (s1.count[t] - s0.count[t]) - (o1.count[t] - o0.count[t]);
    const net = (s1.total - s0.total) - (o1.total - o0.total), m = Math.abs(net), sign = Math.sign(net);
    let words = '';
    if (m === 2 && d.r === sign && d.b + d.n === -sign) words = 'the exchange';
    else {
      for (const t of ['q', 'r', 'b', 'n']) {
        if (d[t] * sign < 0 || d[t] === 0) continue;
        if (m >= VALUE[t] - 1) { words = PIECE[t]; break; }
      }
      if (!words) words = m >= 3 ? 'a piece' : m === 2 ? 'two pawns' : m === 1 ? 'a pawn' : '';
    }
    return { net, words };
  }
  function boardAfter(board, line, plies) {
    let b = board;
    for (let i = 0; i < Math.min(plies, line ? line.length : 0); i++) b = applyMove(b, line[i]);
    return b;
  }
  const mateFor = (p, white) => (p.mate && (white ? p.mate > 0 : p.mate < 0) ? Math.abs(p.mate) : 0);

  // ---- board geometry, for naming tactics ----
  const NAME = { p: 'pawn', n: 'knight', b: 'bishop', r: 'rook', q: 'queen', k: 'king' };
  const STEPS = { n: [[1, 2], [2, 1], [2, -1], [1, -2], [-1, -2], [-2, -1], [-2, 1], [-1, 2]],
                  k: [[1, 0], [1, 1], [0, 1], [-1, 1], [-1, 0], [-1, -1], [0, -1], [1, -1]],
                  b: [[1, 1], [1, -1], [-1, 1], [-1, -1]], r: [[1, 0], [-1, 0], [0, 1], [0, -1]] };
  const raysOf = (t) => (t === 'b' ? STEPS.b : t === 'r' ? STEPS.r : STEPS.b.concat(STEPS.r));
  const square = (f, r) => (f >= 0 && f < 8 && r >= 0 && r < 8 ? f + 8 * r : -1);
  // The squares the piece on square i attacks (a pawn: its two capture squares).
  function attacks(board, i) {
    const p = board[i];
    if (!p) return [];
    const t = p.toLowerCase(), f = i % 8, r = i >> 3, out = [];
    if (t === 'p') {
      for (const df of [-1, 1]) { const j = square(f + df, r + (isWhite(p) ? 1 : -1)); if (j >= 0) out.push(j); }
      return out;
    }
    if (t === 'n' || t === 'k') {
      for (const [df, dr] of STEPS[t]) { const j = square(f + df, r + dr); if (j >= 0) out.push(j); }
      return out;
    }
    for (const [df, dr] of raysOf(t)) {
      for (let k = 1; k < 8; k++) {
        const j = square(f + df * k, r + dr * k);
        if (j < 0) break;
        out.push(j);
        if (board[j]) break;
      }
    }
    return out;
  }
  // The squares of one side's pieces that attack square sq.
  function attackers(board, sq, white) {
    const out = [];
    for (let i = 0; i < 64; i++) if (board[i] && isWhite(board[i]) === white && attacks(board, i).includes(sq)) out.push(i);
    return out;
  }
  const worth = (p) => (p.toLowerCase() === 'k' ? 100 : VALUE[p.toLowerCase()]);
  // A piece (not the king) attacked by the other side, and either undefended
  // or attacked by something worth less.
  function hanging(board, sq) {
    const p = board[sq];
    if (!p || p.toLowerCase() === 'k') return false;
    const atk = attackers(board, sq, !isWhite(p));
    if (!atk.length) return false;
    if (!attackers(board, sq, isWhite(p)).length) return true;
    return Math.min(...atk.map((i) => worth(board[i]))) < worth(p);
  }
  // The pieces a fork by the piece on sq hits: two or more of the king (a
  // check), pieces worth more than it, and undefended pieces (not pawns).
  function forkBy(board, sq) {
    const p = board[sq];
    if (!p) return null;
    const white = isWhite(p), v = worth(p);
    const hits = attacks(board, sq).filter((j) => {
      const q = board[j];
      if (!q || isWhite(q) === white || q.toLowerCase() === 'p') return false;
      return q.toLowerCase() === 'k' || worth(q) > v || !attackers(board, j, !white).length;
    });
    return hits.length >= 2 ? hits.map((j) => board[j].toLowerCase()).sort((a, b) => worth(b) - worth(a)) : null;
  }
  // A pin by the slider on sq: an enemy piece in its line with the king, or
  // a piece worth more, behind it.
  function pinBy(board, sq) {
    const p = board[sq];
    if (!p || !'brq'.includes(p.toLowerCase())) return null;
    const white = isWhite(p), f = sq % 8, r = sq >> 3;
    for (const [df, dr] of raysOf(p.toLowerCase())) {
      let front = '';
      for (let k = 1; k < 8; k++) {
        const j = square(f + df * k, r + dr * k);
        if (j < 0) break;
        const q = board[j];
        if (!q) continue;
        if (isWhite(q) === white) break;
        if (!front) { front = q.toLowerCase(); if (front === 'k' || front === 'p') break; continue; }
        const behind = q.toLowerCase();
        if (behind === 'k' || worth(q) > worth(front)) return { front, behind };
        break;
      }
    }
    return null;
  }
  const after1 = (board, uci) => applyMove(board, uci);
  const forkAfter = (board, uci) => forkBy(after1(board, uci), sqIdx(uci.slice(2, 4)));
  const pinAfter = (board, uci) => pinBy(after1(board, uci), sqIdx(uci.slice(2, 4)));
  // "the king and the rook", "the queen, the rook and the bishop"
  const both = (types) => {
    const names = types.map((t) => 'the ' + NAME[t]);
    return names.length > 1 ? names.slice(0, -1).join(', ') + ' and ' + names[names.length - 1] : names[0];
  };
  // A mate by a rook or queen on the back rank of the mated king.
  function backRank(board, uci) {
    const p = board[sqIdx(uci.slice(0, 2))], to = sqIdx(uci.slice(2, 4));
    if (!p || !'rq'.includes(p.toLowerCase())) return false;
    const king = board.findIndex((q) => q === (isWhite(p) ? 'k' : 'K'));
    return king >= 0 && (to >> 3) === (king >> 3) && ((to >> 3) === 0 || (to >> 3) === 7);
  }
  // How the opponent's reply wins material, when it is a simple tactic: a
  // piece left hanging, a fork or a pin.
  function punishment(board, reply, san, white) {
    if (!reply || !san) return '';
    const to = sqIdx(reply.slice(2, 4)), victim = board[to];
    if (victim && isWhite(victim) === white && hanging(board, to)) {
      return `It leaves the ${NAME[victim.toLowerCase()]} on ${reply.slice(2, 4)} hanging: ${san} takes it.`;
    }
    const fork = forkAfter(board, reply);
    if (fork) return `It allows a fork: ${san} hits ${both(fork)}.`;
    const pin = pinAfter(board, reply);
    if (pin) return `It allows a pin: ${san} pins the ${NAME[pin.front]} to the ${NAME[pin.behind]}.`;
    return '';
  }

  // One sentence on why the move got its rating, from the engine's lines (and,
  // in a review, the opponent's threat before the move: plies[k - 1].threat).
  function reason(k, review, plies, moves) {
    const x = review.grades[k], prev = plies[k - 1], here = plies[k], white = x.white;
    const boards = replay(moves.slice(0, k)), before = boards[k - 1], after = boards[k];
    const pv = (p, n) => (p.pv || []).slice(0, n).join(' ');
    if (here.term === 'checkmate') return 'Checkmate.';
    if (here.term === 'draw') return 'The game ends in a draw here.';
    const theyMate = mateFor(here, !white), weMissed = mateFor(prev, white);
    const reply = here.pvUci && here.pvUci[0], replySan = here.pv && here.pv[0];
    const ignored = prev.threat && prev.threat.uci && reply === prev.threat.uci;
    switch (x.g) {
      case 'brilliant': {
        const gave = materialChange(before, boardAfter(after, here.pvUci, 4), white);
        return `A brilliant sacrifice${gave.net < 0 && gave.words ? ` of ${gave.words}` : ''}: the engine's line shows it pays off.`;
      }
      case 'great':
        return 'The only good move here: every other move loses a lot.';
      case 'book':
        return review.opening ? `A known opening move (${review.opening}).` : 'A known opening move.';
      case 'forced':
        return 'There was no other legal move.';
      default:
        break;
    }
    if (theyMate) {
      if (theyMate === 1 && reply && backRank(after, reply)) return `It allows a back-rank mate: ${replySan}.`;
      if (ignored && theyMate === 1) return `It ignores the threat of mate: ${replySan}.`;
      return `It allows mate in ${theyMate}: ${pv(here, theyMate * 2 - 1)}.`;
    }
    if (weMissed && x.g === 'miss') return `It misses mate in ${weMissed} with ${prev.san}.`;
    const lost = materialChange(before, boardAfter(after, here.pvUci, 4), white);
    if (WEAK.includes(x.g) && lost.net < 0 && lost.words) {
      if (ignored) return `It ignores the threat ${replySan}, which wins ${lost.words}.`;
      return punishment(after, reply, replySan, white) || `It loses ${lost.words}${replySan ? ` after ${replySan}` : ''}.`;
    }
    if (x.g === 'miss') {
      const fork = prev.pvUci && prev.pvUci[0] ? forkAfter(before, prev.pvUci[0]) : null;
      if (fork) return `It misses a fork: ${prev.san} would hit ${both(fork)}.`;
      const could = materialChange(before, boardAfter(before, prev.pvUci, 4), white);
      return could.net > 0 && could.words ? `It misses a chance to win ${could.words} with ${prev.san}.`
        : `It misses a chance to take over with ${prev.san}.`;
    }
    if (WEAK.includes(x.g)) {
      if (ignored) return `It ignores the threat ${replySan}.`;
      return x.after < 40 && x.before >= 40 ? 'It hands the opponent the better game.' : 'It gives away part of the advantage.';
    }
    const move = moves[k - 1];
    const fork = forkAfter(before, move), pin = pinAfter(before, move);
    const capture = !!before[sqIdx(move.slice(2, 4))] || move.length > 4;
    const won = capture ? materialChange(before, boardAfter(after, here.pvUci, 5), white) : { net: 0 };
    if (fork && !mateFor(here, !white)) return `A fork: it hits ${both(fork)}.`;
    if (won.net > 0 && won.words) return `It wins ${won.words}.`;
    if (pin) return `It pins the ${NAME[pin.front]} to the ${NAME[pin.behind]}.`;
    if (x.after >= 70) return 'It keeps a winning position.';
    if (x.after >= 55) return 'It keeps the advantage.';
    if (x.after >= 45) return 'It keeps the balance.';
    return 'It holds on in a difficult position.';
  }

  // "Best was ...", with what the best move does, when its line shows it.
  function bestNote(k, review, plies, moves) {
    const x = review.grades[k], prev = plies[k - 1], here = plies[k], white = x.white;
    if (!prev || !prev.san) return '';
    const boards = replay(moves.slice(0, k)), before = boards[k - 1], after = boards[k];
    const best = prev.pvUci && prev.pvUci[0], san = prev.san, mate = mateFor(prev, white);
    if (mate === 1) return `Best was ${san}, checkmate.`;
    if (mate) return `Best was ${san}, with mate in ${mate}.`;
    const reply = here.pvUci && here.pvUci[0], t = prev.threat;
    const safety = (from) => { const p = before[sqIdx(from)]; return p ? `Best was ${san}, moving the ${NAME[p.toLowerCase()]} to safety.` : ''; };
    if (t && t.uci && reply === t.uci && (!prev.pvUci || prev.pvUci[1] !== t.uci)) {
      // the move played let the threat through, and the best line does not
      if (best && best.slice(0, 2) === t.uci.slice(2, 4)) return safety(best.slice(0, 2)) || `Best was ${san}.`;
      return `Best was ${san}, which stops ${t.san}.`;
    }
    const fork = best ? forkAfter(before, best) : null;
    if (fork) return `Best was ${san}, a fork of ${both(fork)}.`;
    const gain = materialChange(before, boardAfter(before, prev.pvUci, 4), white);
    if (gain.net > 0 && gain.words) return `Best was ${san}, winning ${gain.words}.`;
    if (reply && best) {  // the move left a piece hanging that the best move takes to safety
      const to = sqIdx(reply.slice(2, 4)), victim = after[to];
      if (victim && isWhite(victim) === white && hanging(after, to) && best.slice(0, 2) === reply.slice(2, 4)) return safety(best.slice(0, 2));
    }
    return `Best was ${san}.`;
  }

  // ---- analysis entries ----
  // Search budget per position: two lines (for Great moves), a fixed node
  // budget (the same review on every device).
  const REVIEW = { nodes: 250000, lines: 2 };
  // A review entry from the engine's analysis (teko_analyse), scores for White.
  function plyFromAnalysis(a) {
    if (a.terminal) return { turn: a.turn, legal: 0, book: [], inBook: false, term: a.terminal === 'checkmate' ? 'checkmate' : 'draw' };
    const s = a.turn === 'w' ? 1 : -1, l2 = a.lines && a.lines[1];
    return { turn: a.turn, legal: a.legal, check: !!a.check, book: a.book, inBook: a.inBook, best: a.best, san: a.san,
             cp: s * a.score, mate: s * a.mate, depth: a.depth, pv: a.pv.slice(0, 8), pvUci: a.pvUci.slice(0, 8),
             second: l2 ? { cp: s * l2.score, mate: s * l2.mate } : null };
  }
  // The exact value of the last position of a game decided on the board.
  const endPly = (turn, legal, status) => ({ turn, legal, book: [], inBook: false, term: status === 'checkmate' ? 'checkmate' : 'draw' });

  const api = { RATINGS, WEAK, KEY_MOMENTS, GOOD, REVIEW, winChance, scoreChance, whiteChance, moveAccuracy, accuracyOf,
                rateGame, phaseOf, phaseRating, gameRating, RATING_TABLE, RATING_TABLES, reason, bestNote, replay, applyMove, positionHash, material,
                plyFromAnalysis, endPly, materialChange, openingName, attacks, attackers, hanging, forkBy, pinBy, backRank };
  if (typeof module === 'object' && module.exports) module.exports = api;
  else root.TekoReview = api;
})(this);
