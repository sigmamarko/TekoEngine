// The game: your moves, the engine's moves, premoves, hints, new games.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

import { FULL_MS, TekoHumanBook } from './config.js';
import { FILES, isWhite, NAMES, sqIdx, turnAfter } from './chess.js';
import { newId, S, save } from './state.js';
import { $, closeModal, motionOff, pieceSvg, toast } from './ui.js';
import { askState, call, knownState } from './engine.js';
import {
  analysisMode, closeKey, engineArgs, fresh, legal, myTurn, over, result, shownBoard, strengthVal
} from './game.js';
import { dropReview } from './ratings.js';
import { moveSound, sound } from './sound.js';
import { celebrate, hand, marks, renderBoard } from './board.js';
import { renderAll } from './render.js';
import { altPlay, ensurePos } from './explore.js';
import { recordGame } from './history.js';
import { liveQueue, reopenReview } from './review.js';

// Brings S.st up to date with S.moves (repeats if the game changed meanwhile)
// and draws it: at once if the position is known already.
export async function refresh() {
  const key = S.moves.join(' ');
  let st = knownState(key);
  if (!st) {
    st = await askState(key);
    if (key !== S.moves.join(' ')) return refresh();
    if (!st.ok) { S.moves = []; return refresh(); }
  }
  const wasOver = over(), firstLoad = !S.st;
  S.st = st;
  save();
  if (!wasOver && over() && !firstLoad) {  // the game ended just now (not a finished game reloaded)
    recordGame();
    setTimeout(() => sound('end'), 120);
    if (result().kind === 'you') setTimeout(celebrate, 200);
  }
  renderAll();
  if (over()) ensurePos();
}

// After a change of S.moves by you: the board shows it at once, even if the
// engine is busy (rating a move, say) and can only answer in a moment.
function changed() {
  save();
  if (!knownState(S.moves.join(' '))) renderAll();
  return refresh();
}

// One search, if it is the engine's turn. Returns the move it played (SAN),
// '' if it did not move, or 'again' if the game changed while it thought.
async function engineSearch() {
  if (!fresh()) {
    const key = S.moves.join(' ');
    const st = await askState(key);
    if (key !== S.moves.join(' ')) return 'again';
    if (st.ok) S.st = st;
  }
  if (!fresh() || over() || turnAfter(S.moves.length) === S.color) return '';
  const lim = engineArgs(), limited = !!strengthVal();
  S.thinkStart = performance.now();
  S.thinkMs = limited ? 0 : FULL_MS;
  renderAll();
  const before = S.moves.join(' ');
  const engineColor = turnAfter(S.moves.length);
  let r = null;
  try {
    // At the human-like strengths it opens the way people do: from its human book
    const book = lim.human > -100 && TekoHumanBook ? TekoHumanBook.pick(S.moves, lim.human) : null;
    const mv = book && legal().find((m) => m.uci === book);
    if (mv) r = { ok: true, best: book, san: mv.san, book: true, depth: 0, nodes: 0, score: 0, mate: 0, pv: [mv.san], pvUci: [book] };
    else r = await call('think', { moves: before, movetime: FULL_MS, depth: 0, defensive: S.defensive, elo: lim.elo, human: lim.human });
    // A limited engine answers almost at once; it takes a moment, as a player
    // would, a little less for a known opening move.
    const wait = limited ? (r && r.book ? 300 : 500) + Math.random() * 500 - (performance.now() - S.thinkStart) : 0;
    if (wait > 0) await new Promise((ok) => setTimeout(ok, wait));
  } catch (e) { r = null; }
  if (S.moves.join(' ') !== before || turnAfter(S.moves.length) === S.color) return 'again';
  if (S.resigned || !r || !r.ok) return '';
  S.moves.push(r.best);
  S.info = r;
  S.hint = null;
  const sign = engineColor === 'w' ? 1 : -1;
  if (!r.book) S.evalWhite = r.mate ? { mate: sign * r.mate } : { cp: sign * r.score };
  save();
  return r.san;
}

// Lets the engine move if it is its turn. Only one search runs at a time;
// if the game changes while it thinks (take back, new game, other colour),
// the answer is dropped and the engine looks again.
export async function engineMove() {
  if (!S.ready || S.busy) return;
  S.busy = true;
  let out = '';
  try {
    out = await engineSearch();
  } finally {
    S.busy = false;
  }
  await refresh();
  liveQueue();
  if (out === 'again') engineMove();
  else if (out) {
    moveSound(out);
    if (S.premove) setTimeout(runPremove, motionOff.matches ? 0 : 200);  // let the engine's piece land first
  } else if (S.premove) { S.premove = null; renderBoard(); }
}

// Plays the queued premove if it is legal now; otherwise drops it.
function runPremove() {
  const pm = S.premove;
  if (!pm) return;
  S.premove = null;
  const options = myTurn() ? legal().filter((m) => m.uci.slice(0, 4) === pm.from + pm.to) : [];
  if (!options.length) { renderBoard(); return; }
  play((options.find((m) => m.uci[4] === 'q') || options[0]).uci, true);
}

// Your move, in the game or, once it is over, on the board to explore.
async function play(uci, viaDrag) {
  if (analysisMode()) { altPlay(uci, viaDrag); return; }
  const mv = legal().find((m) => m.uci === uci);
  S.sel = null;
  S.hint = null;
  if (viaDrag) hand.dropped = uci;
  S.moves.push(uci);
  const answered = changed();
  if (mv) moveSound(mv.san);
  await answered;
  liveQueue();  // rates your move before the engine starts thinking
  engineMove();
}

// Makes the move from -> to if it is legal, asking first what a pawn becomes.
export function tryMove(from, to, viaDrag) {
  const options = legal().filter((m) => m.uci.slice(0, 4) === from + to);
  if (!options.length) return false;
  if (options.length > 1) showPromotion(from, to, viaDrag);
  else play(options[0].uci, viaDrag);
  return true;
}

// The promotion choice opens as a strip of pieces on the promotion square's file.
function showPromotion(from, to, viaDrag) {
  if (hand.ghost) { hand.ghost.remove(); hand.ghost = null; }
  const f = FILES.indexOf(to[0]), r = +to[1] - 1;
  const col = S.flipped ? 7 - f : f, up = (S.flipped ? r : 7 - r) === 7;
  const white = isWhite(shownBoard()[sqIdx(from)] || (S.color === 'w' ? 'P' : 'p'));  // the side promoting
  const promo = $('promo');
  const pieces = ['q', 'n', 'r', 'b'].map((p) =>
    `<button data-p="${p}" aria-label="${NAMES[p]}">${pieceSvg(white ? p.toUpperCase() : p)}</button>`).join('');
  promo.innerHTML = `<div class="strip${up ? ' up' : ''}" style="left:${col * 12.5}%;${up ? 'bottom' : 'top'}:0">${pieces}` +
    '<button class="x" aria-label="Cancel"><svg class="ico" viewBox="0 0 24 24"><path d="M6 6l12 12M18 6 6 18"/></svg></button></div>';
  promo.hidden = false;
  promo.onclick = (e) => {
    const btn = e.target.closest('button');
    promo.hidden = true;
    if (btn && btn.dataset.p) play(from + to + btn.dataset.p, viaDrag);
    else { S.sel = null; renderBoard(); }
  };
  promo.querySelector('button').focus({ preventScroll: true, focusVisible: false });
}

// A hint: the neutral engine's choice after a second.
export async function getHint() {
  if (!myTurn() || S.hinting) return;
  S.hinting = true;
  S.sel = null;
  renderAll();
  const key = S.moves.join(' ');
  let r = null;
  try { r = await call('think', { moves: key, movetime: 1000, depth: 0, defensive: false, elo: 0 }); } catch (e) { r = null; }
  S.hinting = false;
  if (r && r.ok && key === S.moves.join(' ')) S.hint = { key, uci: r.best, san: r.san, book: r.book };
  renderAll();
}

export async function newGame() {
  opening++;
  dropReview();
  Object.assign(S, { moves: [], sel: null, info: null, evalWhite: null, resigned: '', view: null, hint: null, closed: null, premove: null, gameId: newId() });
  marks.squares.clear();
  marks.arrows.clear();
  call('newGame');  // it answers in order, so nothing has to wait for this
  await changed();
  engineMove();
}

// Takes back your last move, with TekoEngine's reply.
export async function takeBack() {
  if (!S.moves.length) return;
  do S.moves.pop(); while (S.moves.length && turnAfter(S.moves.length) !== S.color);
  dropReview();
  Object.assign(S, { sel: null, info: null, resigned: '', view: null, hint: null, premove: null });
  await changed();
  engineMove();
}

export function resign() {
  Object.assign(S, { resigned: S.color, sel: null, hint: null, view: null, premove: null });
  save();
  recordGame();
  renderAll();
  sound('end');
}

// Changes sides; the engine moves at once if it is now its turn.
export function setColor(c) {
  if (S.color === c) return;
  S.color = c;
  S.flipped = c === 'b';
  S.sel = null;
  S.hint = null;
  S.view = null;
  S.premove = null;
  dropReview();
  save();
  renderAll();
  engineMove();
}

// Opens a game from the list on the board: finished, to step through,
// explore, review or retry. The game on the board stays until the engine has
// answered about this one, then they change places in one go.
let opening = 0;  // counts, so that only what you asked for last is shown
export async function openGame(g) {
  const me = ++opening;
  S.reviewRun++;  // stops a review and a best line being played
  S.lineRun++;
  closeModal($('historyBox'));
  const st = await askState(g.moves.join(' '));
  if (me !== opening) return;
  if (!st.ok) { toast('This game could not be opened'); return; }
  dropReview();
  Object.assign(S, { moves: g.moves.slice(), color: g.color, resigned: g.resigned || '', gameId: g.id, view: null, sel: null, hint: null,
                     premove: null, info: null, evalWhite: null, pos: null, st, flipped: g.color === 'b' });
  marks.squares.clear();
  marks.arrows.clear();
  save();
  call('newGame');
  S.closed = closeKey();
  if (g.review && g.review.key === closeKey() && Array.isArray(g.review.plies) && g.review.plies.length === S.moves.length + 1) {
    reopenReview(g.review);
  }
  renderAll();
  ensurePos();
}
