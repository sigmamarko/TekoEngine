// Your games: the finished games, kept in this browser.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

import { OPENINGS, TekoReview } from './config.js';
import { newId, S, save } from './state.js';
import { $, esc } from './ui.js';
import { closeKey, result, strengthName } from './game.js';
import { ratings } from './ratings.js';

// Each entry: {id, date, moves, color, strength, defensive, resigned, result,
// opening, acc, review}; the review's analysis is kept for the most recent
// reviewed games only, so that the list stays small.
const HISTORY_KEY = 'teko-history-v1', HISTORY_MAX = 50, HISTORY_REVIEWS = 10;
let games = [];
try {
  const d = JSON.parse(localStorage.getItem(HISTORY_KEY) || '[]');
  if (Array.isArray(d)) games = d.filter((g) => g && typeof g.id === 'string' && Array.isArray(g.moves) && g.result);
  for (const g of games) g.strength = String(g.strength).replace('chess.com', 'Chess.com').replace('real feel', 'Real feel');  // as earlier versions wrote it
} catch (e) {}
function saveGames() {
  let kept = 0;
  for (const g of games) if (g.review && ++kept > HISTORY_REVIEWS) delete g.review;
  games = games.slice(0, HISTORY_MAX);
  try { localStorage.setItem(HISTORY_KEY, JSON.stringify(games)); } catch (e) {
    for (const g of games) delete g.review;  // the storage is full: keep the games, drop their analyses
    try { localStorage.setItem(HISTORY_KEY, JSON.stringify(games)); } catch (e2) {}
  }
}
export const findGame = (id) => games.find((g) => g.id === id);
export function deleteGame(id) {
  games = games.filter((g) => g.id !== id);
  saveGames();
  renderHistory();
}
export function clearGames() {
  games = [];
  saveGames();
  renderHistory();
}

const openingOf = (moves) => TekoReview.openingName(TekoReview.replay(moves), OPENINGS);
// Adds the finished game (or updates it); a game taken back and played on
// differently becomes a new entry.
export function recordGame() {
  const res = result();
  if (!res || !S.moves.length) return null;
  let g = findGame(S.gameId);
  if (g && g.moves.join(' ') !== S.moves.join(' ')) { S.gameId = newId(); g = null; save(); }
  if (!g) { g = { id: S.gameId, date: Date.now() }; games.unshift(g); }
  Object.assign(g, { moves: S.moves.slice(), color: S.color, strength: strengthName(), defensive: S.defensive, resigned: S.resigned || '',
                     result: { kind: res.kind, tag: res.tag, title: res.title, text: res.text }, opening: openingOf(S.moves) });
  saveGames();
  if (!$('historyBox').hidden) renderHistory();
  return g;
}
// A finished review adds the accuracies and its analysis to the game's entry.
export function recordReview(rv) {
  const r = ratings();
  if (!r || rv.key !== closeKey()) return;
  const g = recordGame();
  if (!g) return;
  const you = S.color, eng = you === 'w' ? 'b' : 'w';
  g.acc = { you: r.acc[you], engine: r.acc[eng] };
  g.review = { key: rv.key, depth: rv.depth, nodes: rv.nodes, plies: rv.plies };
  games = [g, ...games.filter((x) => x !== g)];
  saveGames();
}

// The dialog's list.
const when = (t) => new Date(t).toLocaleString([], { month: 'short', day: 'numeric', hour: '2-digit', minute: '2-digit' });
export function renderHistory() {
  const n = games.length, win = games.filter((g) => g.result.kind === 'you').length, draw = games.filter((g) => g.result.kind === 'draw').length;
  const accs = games.map((g) => g.acc && g.acc.you).filter((a) => typeof a === 'number');
  $('histStats').textContent = !n ? 'Your finished games appear here.'
    : `${n} game${n === 1 ? '' : 's'}: ${win} win${win === 1 ? '' : 's'}, ${draw} draw${draw === 1 ? '' : 's'}, ${n - win - draw} loss${n - win - draw === 1 ? '' : 'es'}` +
      (accs.length ? ` · average accuracy ${(accs.reduce((s, a) => s + a, 0) / accs.length).toFixed(1)} in ${accs.length} reviewed` : '') + '.';
  $('histList').innerHTML = games.map((g) => {
    const kind = g.result.kind === 'you' ? ['win', 'Win'] : g.result.kind === 'draw' ? ['draw', 'Draw'] : ['loss', 'Loss'];
    const meta = [g.opening, `${Math.ceil(g.moves.length / 2)} moves`, when(g.date)];
    const why = g.result.text + (g.acc && typeof g.acc.you === 'number' ? ` Accuracy ${g.acc.you.toFixed(1)}.` : '');
    return `<div class="hrow" data-id="${esc(g.id)}"><span class="hres ${kind[0]}">${kind[1]}</span>` +
      `<div class="hmain"><b>You (${g.color === 'w' ? 'White' : 'Black'}) vs ${esc(g.strength)}</b><small>${esc(meta.filter(Boolean).join(' · '))}</small>` +
      `<small class="hwhy">${esc(why)}</small></div>` +
      `<button class="small" data-open="${esc(g.id)}">Open</button>` +
      `<button class="small hdel" data-del="${esc(g.id)}" aria-label="Delete this game" title="Delete"><svg class="ico" viewBox="0 0 24 24" aria-hidden="true"><path d="M4 7h16"/><path d="M10 11v6M14 11v6"/><path d="M6 7l1 13h10l1-13"/><path d="M9 7V4h6v3"/></svg></button></div>`;
  }).join('');
  $('histClear').hidden = !n;
}
