// Move ratings: from the finished game's review, or live while you play. The
// rules are in ../shared/review-core.js (TekoReview).
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

import { KEY_MOMENTS, OPENINGS, TekoReview, WEAK } from './config.js';
import { S } from './state.js';
import { closeKey, over } from './game.js';

// The ratings, accuracy, phases and explanations come from review-core.js
// (TekoReview). Every position is analysed by the neutral engine with a fixed
// node budget from a cleared hash table, so a game always gets the same review.

// The finished game's review (S.review) and its ratings.
let ratingCache = null;  // the review's ratings, worked out once
export const reviewFor = () => (S.review && S.review.key === closeKey() ? S.review : null);
export const reviewDone = () => { const r = reviewFor(); return r && r.done && over() ? r : null; };
export const forgetRatings = () => { ratingCache = null; };  // the review's analysis changed
export const dropReview = () => { S.reviewRun++; S.review = null; ratingCache = null; S.alt = null; S.retry = null; };
export function ratings() {
  const rv = reviewDone();
  if (!rv) return null;
  if (!ratingCache || ratingCache.rv !== rv) {
    try { ratingCache = Object.assign(TekoReview.rateGame(rv.plies, S.moves, OPENINGS), { rv }); } catch (e) { dropReview(); return null; }
  }
  return ratingCache;
}
// The rating of move k (1 is White's first), from the review or rated live.
export const rating = (k) => { const r = ratings() || liveRatings(); return r && k > 0 ? r.grades[k] || null : null; };

// Ratings while you play: every position analysed so far (review.js), rated
// with the review's rules.
export const liveCache = new Map();  // moves (joined) -> review entry for that position
let liveVersion = 0, liveMemo = null;
export function addLive(key, ply) {
  liveCache.set(key, ply);
  liveVersion++;
  if (liveCache.size > 3000) liveCache.delete(liveCache.keys().next().value);
}
function livePlies() {  // from the start of the game as far as they go
  const plies = [];
  for (let k = 0; k <= S.moves.length; k++) {
    const p = liveCache.get(S.moves.slice(0, k).join(' '));
    if (!p) break;
    plies.push(p);
  }
  return plies;
}
export function liveRatings() {
  if (!S.liveRate) return null;
  const movesKey = S.moves.join(' ');
  if (liveMemo && liveMemo.movesKey === movesKey && liveMemo.version === liveVersion) return liveMemo.r;
  const plies = livePlies();
  let r = null;
  if (plies.length >= 2) {
    try { r = Object.assign(TekoReview.rateGame(plies, S.moves.slice(0, plies.length - 1), OPENINGS), { plies }); } catch (e) { r = null; }
  }
  liveMemo = { movesKey, version: liveVersion, r };
  return r;
}

// They survive a reload, like the game itself.
const LIVE_KEY = 'teko-live-v1';
export function saveLive() {
  try { localStorage.setItem(LIVE_KEY, JSON.stringify({ moves: S.moves, plies: livePlies() })); } catch (e) {}
}
export function restoreLive() {
  try {
    const d = JSON.parse(localStorage.getItem(LIVE_KEY) || 'null');
    if (d && Array.isArray(d.moves) && Array.isArray(d.plies) && d.plies.every(isPly)) d.plies.forEach((p, k) => addLive(d.moves.slice(0, k).join(' '), p));
  } catch (e) {}
}
// An analysis as review-core.js stores it (plyFromAnalysis)
export const isPly = (p) => !!p && (p.turn === 'w' || p.turn === 'b') && Array.isArray(p.book);

export const sideOf = (k) => (k % 2 ? 'w' : 'b');
const movesWhere = (test) => { const r = ratings(), out = []; if (r) for (let k = 1; k < r.grades.length; k++) if (test(r.grades[k], k)) out.push(k); return out; };
export const keyMoments = () => movesWhere((x) => KEY_MOMENTS.includes(x.g));
export const myMistakes = () => movesWhere((x, k) => sideOf(k) === S.color && WEAK.includes(x.g));
