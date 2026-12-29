// Runs the game review, and rates moves while you play. A review gives every
// position the same work (a fixed number of nodes, from a cleared hash table),
// so a game always gets the same review.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

import { DEPTH_ORDER, DEPTHS, LIVE_NODES, TekoReview, THREAT_NODES, WEAK } from './config.js';
import { turnAfter } from './chess.js';
import { S } from './state.js';
import { toast } from './ui.js';
import { call } from './engine.js';
import { closeKey, over } from './game.js';
import { addLive, forgetRatings, liveCache, ratings, reviewFor } from './ratings.js';
import { renderReview } from './review-card.js';
import { renderAll } from './render.js';
import { ensurePos } from './explore.js';
import { recordReview } from './history.js';

// A finished review survives a reload; it belongs to one game (closeKey).
const REVIEW_KEY = 'teko-review-v1';
export function restoreReview() {
  try {
    const d = JSON.parse(localStorage.getItem(REVIEW_KEY) || 'null');
    if (d && [1, 2, 3].includes(d.v) && d.key === closeKey() && Array.isArray(d.plies) && d.plies.length === S.moves.length + 1 &&
        d.plies.every((p) => p && (p.turn === 'w' || p.turn === 'b') && Array.isArray(p.book))) {
      S.review = { key: d.key, nodes: d.nodes, plies: d.plies, done: true, depth: DEPTH_ORDER.includes(d.depth) ? d.depth : 'quick', sharp: null };
    }
  } catch (e) {}
}

// Shows the review kept with one of your games.
export function reopenReview(saved) {
  S.review = { key: saved.key, nodes: saved.nodes, plies: saved.plies, done: true, depth: saved.depth || 'quick', sharp: null };
  forgetRatings();
  try { localStorage.setItem(REVIEW_KEY, JSON.stringify({ v: 3, ...saved })); } catch (e) {}
}
const saveReview = () => {
  const rv = S.review;
  if (!rv || !rv.done) return;
  try { localStorage.setItem(REVIEW_KEY, JSON.stringify({ v: 3, key: rv.key, depth: rv.depth, nodes: rv.nodes, plies: rv.plies })); } catch (e) {}
  recordReview(rv);
};

// The review: a quick pass, ready as soon as it ends; the opponent's threat
// before each weak move; then, at a deeper setting, every position again.
export async function startReview() {
  if (!S.ready) { S.reviewWanted = true; return; }
  if (!over() || reviewFor()) return;
  const key = closeKey(), moves = S.moves.slice(), gen = ++S.reviewRun, lines = TekoReview.REVIEW.lines;
  const ended = S.resigned ? '' : S.st.status;  // decided on the board: mate or a draw
  S.review = { key, nodes: DEPTHS.quick.nodes, plies: [], done: false, depth: '', sharp: null };
  forgetRatings();
  S.closed = key;
  renderAll();
  try {
    await call('newGame');
    for (let k = 0; k <= moves.length; k++) {
      if (gen !== S.reviewRun) return;
      if (k === moves.length && ended) {  // the last position's value is exact
        S.review.plies.push(TekoReview.endPly(turnAfter(k), S.st.legal.length, ended));
        break;
      }
      const a = await call('analyse', { moves: moves.slice(0, k).join(' '), nodes: DEPTHS.quick.nodes, lines });
      if (gen !== S.reviewRun) return;
      if (!a || !a.ok) throw new Error('no analysis');
      S.review.plies.push(TekoReview.plyFromAnalysis(a));
      renderReview();
    }
    S.review.done = true;
    S.review.depth = 'quick';
    forgetRatings();
    const deeper = DEPTH_ORDER.indexOf(S.reviewDepth) > 0;
    if (deeper) S.review.sharp = { depth: S.reviewDepth, k: 0, total: moves.length + 1 };  // next: a deeper pass
    saveReview();
    renderAll();
    ensurePos();
    await findThreats(gen);
    if (deeper) await sharpen(gen, S.reviewDepth);
  } catch (e) {
    if (gen !== S.reviewRun) return;
    if (S.review && S.review.done) { S.review.sharp = null; toast('The deeper review stopped'); }
    else { S.review = null; toast('The review could not finish'); }
  }
  renderAll();
  ensurePos();
}

// Analyses every position again with a deeper search, replacing the quick
// entries one by one, so the ratings and numbers sharpen as it goes.
export async function sharpen(gen, depth) {
  const rv = S.review, moves = S.moves.slice(), nodes = DEPTHS[depth].nodes, lines = TekoReview.REVIEW.lines;
  const total = rv.plies[moves.length] && rv.plies[moves.length].term ? moves.length : moves.length + 1;
  rv.sharp = { depth, k: 0, total };
  renderReview();
  await call('newGame');
  for (let k = 0; k < total; k++) {
    if (gen !== S.reviewRun) return;
    const a = await call('analyse', { moves: moves.slice(0, k).join(' '), nodes, lines });
    if (gen !== S.reviewRun) return;
    if (!a || !a.ok) throw new Error('no analysis');
    const p = TekoReview.plyFromAnalysis(a);
    if (rv.plies[k] && rv.plies[k].threat !== undefined) p.threat = rv.plies[k].threat;
    rv.plies[k] = p;
    rv.sharp.k = k + 1;
    forgetRatings();
    renderAll();
  }
  Object.assign(rv, { depth, nodes, sharp: null });
  forgetRatings();
  saveReview();
  await findThreats(gen);
  renderAll();
}

// The opponent's threat before each weak move, for "it ignores the threat".
async function findThreats(gen) {
  const rv = S.review, r = ratings();
  if (!rv || !r) return;
  let found = false;
  for (let k = 1; k < r.grades.length; k++) {
    if (gen !== S.reviewRun) return;
    if (!WEAK.includes(r.grades[k].g) || rv.plies[k - 1].threat !== undefined) continue;
    const t = await call('threat', { moves: S.moves.slice(0, k - 1).join(' '), nodes: THREAT_NODES });
    if (gen !== S.reviewRun) return;
    rv.plies[k - 1].threat = t && t.ok && !t.none && t.pvUci && t.pvUci.length ? { uci: t.pvUci[0], san: t.san, mate: t.mate || 0 } : null;
    found = true;
  }
  if (found) { forgetRatings(); saveReview(); renderAll(); }
}

// ---- rating moves while you play ----
// Each position is analysed as it arises (the neutral engine, two lines, a
// smaller budget than the review). The analysis of your move runs before the
// engine thinks.
let liveBusy = false;
export async function liveQueue() {
  if (!S.liveRate || !S.ready || liveBusy || (reviewFor() && !reviewFor().done)) return;
  let k = 0;
  while (k <= S.moves.length && liveCache.has(S.moves.slice(0, k).join(' '))) k++;
  if (k > S.moves.length) return;
  const key = S.moves.slice(0, k).join(' ');
  liveBusy = true;
  let a = null;
  try { a = await call('analyse', { moves: key, nodes: LIVE_NODES, lines: 2 }); } catch (e) { a = null; }
  liveBusy = false;
  if (a && a.ok) {
    addLive(key, TekoReview.plyFromAnalysis(a));
    renderAll();
    liveQueue();
  }
}
