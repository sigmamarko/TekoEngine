// Stepping through the game, exploring other moves on the board, playing the
// best line, and retrying your mistakes.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

import { TekoReview } from './config.js';
import { S } from './state.js';
import { sleep } from './ui.js';
import { askState, call } from './engine.js';
import { analysisMode, legal, linesCache, posFresh, posKey, sanList, shownN } from './game.js';
import { myMistakes, rating, reviewDone, reviewFor, sideOf } from './ratings.js';
import { moveSound, sound } from './sound.js';
import { flash, hand, renderArrows } from './board.js';
import { renderEval } from './panels.js';
import { renderStatus } from './status.js';
import { renderAll } from './render.js';

// Steps through the game: n is a move count (0 = start position).
export function go(n) {
  S.lineRun++;
  const live = S.moves.length, before = S.alt ? -1 : shownN();
  S.alt = null;
  S.retry = null;
  n = Math.max(0, Math.min(n, live));
  S.view = n === live ? null : n;
  S.sel = null;
  S.premove = null;
  renderAll();
  if (n === before + 1 && sanList()[n - 1]) {
    const r = rating(n);
    if (r && r.g === 'brilliant') sound('brilliant');
    else {
      moveSound(sanList()[n - 1]);
      if (r && (r.g === 'great' || r.g === 'blunder')) setTimeout(() => sound(r.g), 90);
    }
  }
  ensurePos();
}

// Plays the best line from before the shown move on the board, move by move.
export async function showBestLine() {
  const rv = reviewDone(), n = shownN(), prev = rv && n > 0 ? rv.plies[n - 1] : null;
  if (!prev || !prev.pvUci || !prev.pvUci.length) return;
  go(n - 1);
  const run = ++S.lineRun, line = prev.pvUci.slice(0, 6);
  S.alt = { base: n - 1, line: [], sans: [], mode: 'explore', auto: true };
  renderAll();
  ensurePos();
  for (const uci of line) {
    const t0 = performance.now();
    while (run === S.lineRun && S.alt && !posFresh() && performance.now() - t0 < 4000) await sleep(40);
    if (run !== S.lineRun || !S.alt || !posFresh()) return;
    await sleep(S.alt.line.length ? 650 : 350);
    if (run !== S.lineRun || !S.alt) return;
    altPlay(uci);
  }
  if (run === S.lineRun && S.alt) { S.alt.auto = false; renderAll(); }
}

// Works out the legal moves of the position on the board (S.pos), then its best
// lines. The lines take longer, so they are asked for second.
export async function ensurePos() {
  if (!analysisMode()) return;
  const key = posKey(), asked = posFresh() ? null : askState(key);
  ensureLines();
  if (!asked) return;
  let st = null;
  try { st = await asked; } catch (e) { st = null; }
  if (!st || !st.ok || key !== posKey()) return;
  S.pos = { key, st };
  renderAll();
}

// The engine's three best lines for the position on the board, worked out
// when it is first shown.
let linesBusy = false;
async function ensureLines() {
  if (!analysisMode() || (S.alt && S.alt.mode === 'retry')) return;
  if (reviewFor() && !reviewFor().done) return;  // the review runs alone, so it is the same every time
  const key = posKey();
  if (linesCache.has(key) || linesBusy) return;
  linesBusy = true;
  let a = null;
  try { a = await call('analyse', { moves: key, nodes: 300000, lines: 3 }); } catch (e) { a = null; }
  linesBusy = false;
  if (a && a.ok) {
    linesCache.set(key, a);
    if (linesCache.size > 300) linesCache.delete(linesCache.keys().next().value);
  }
  renderStatus();
  renderEval();
  renderArrows();
  if (posKey() !== key) ensureLines();  // the board moved on meanwhile
}

// A move made on the board of a finished game.
export function altPlay(uci, viaDrag) {
  const mv = legal().find((m) => m.uci === uci);
  if (!mv) return;
  S.sel = null;
  if (viaDrag) hand.dropped = uci;
  if (S.alt && S.alt.mode === 'retry') { retryAttempt(uci, mv.san); return; }
  if (!S.alt) S.alt = { base: shownN(), line: [], sans: [], mode: 'explore' };
  S.alt.line.push(uci);
  S.alt.sans.push(mv.san);
  renderAll();
  moveSound(mv.san);
  ensurePos();
}

// ---- retry: find a better move at each of your mistakes ----
export function startRetry() {
  const list = myMistakes();
  if (!list.length) return;
  S.retry = { list, idx: 0, solved: 0, state: 'ask', msg: '', busy: false };
  retryGoto(0);
}
function retryGoto(i) {
  const R = S.retry, k = R.list[i];
  Object.assign(R, { idx: i, state: 'ask', msg: '', busy: false });
  S.view = k - 1 >= S.moves.length ? null : k - 1;
  S.alt = { base: k - 1, line: [], mode: 'retry' };
  S.sel = null;
  renderAll();
  ensurePos();
}
async function retryAttempt(uci, san) {
  const R = S.retry, k = R.list[R.idx], rv = reviewDone(), prev = rv.plies[k - 1], white = sideOf(k) === 'w';
  S.alt.line = [uci];
  R.busy = true;
  R.msg = `Checking ${san}…`;
  renderAll();
  moveSound(san);
  let ok = uci === prev.best;
  if (!ok) {
    let a = null;
    try { a = await call('analyse', { moves: S.moves.slice(0, k - 1).concat([uci]).join(' '), nodes: 150000, lines: 1 }); } catch (e) { a = null; }
    if (S.retry !== R) return;  // the retry was left meanwhile
    if (a && a.ok) {
      const w = TekoReview.whiteChance(TekoReview.plyFromAnalysis(a)), b = TekoReview.whiteChance(prev);
      ok = (white ? b - w : w - b) < 4;  // gives away less than 4 points of winning chances
    }
  }
  R.busy = false;
  if (ok) {
    R.solved++;
    R.state = 'solved';
    R.msg = uci === prev.best ? `Correct: ${san} is the best move.` : `Good: ${san} works too. The engine's choice was ${prev.san}.`;
    sound('promote');
    flash('ok');
  } else {
    R.state = 'ask';
    R.msg = `${san} is no better. Try again, or show the solution.`;
    S.alt.line = [];
    setTimeout(() => sound('illegal'), 120);
    flash('no');
  }
  renderAll();
  ensurePos();
}
export function retryAct(act) {
  const R = S.retry;
  if (!R) return;
  const k = R.list[R.idx], prev = reviewDone().plies[k - 1];
  if (act === 'solution') {
    Object.assign(R, { state: 'shown', msg: `The best move was ${prev.san}.` });
    S.alt.line = [prev.best];
    renderAll();
    ensurePos();
  } else if (act === 'skip' || act === 'next') {
    if (R.idx + 1 < R.list.length) retryGoto(R.idx + 1);
    else { R.state = 'done'; S.alt.line = []; renderAll(); ensurePos(); }
  } else if (act === 'exit') go(R.list[R.idx]);
}
