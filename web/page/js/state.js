// The state of the game and the settings (S), kept in this browser.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

import { BOARDS, DEPTH_ORDER, PIECE_STYLES, SCALES } from './config.js';

export const newId = () => Date.now().toString(36) + Math.random().toString(36).slice(2, 7);

export const S = {
  moves: [], color: 'w', flipped: false, scale: 'cf', cf: 0, elo: 0, defensive: true, sound: true, resigned: '',
  st: null, sel: null, busy: false, ready: false, failed: '', info: null, evalWhite: null,
  closed: null, view: null, hint: null, hinting: false, thinkStart: 0, thinkMs: 0, premove: null,
  review: null,  // the game review: {key, nodes, plies, done, depth, sharp}, see review.js
  alt: null, pos: null, retry: null,  // exploring and retrying on the board of a finished game
  liveRate: false,                     // rate moves during the game
  board: 'green', pieces: 'classic', page: 'auto',  // looks
  setOpen: null,                       // the settings card unfolded (null: open on wide screens)
  reviewDepth: 'standard',             // how deep the review sharpens after its quick pass
  gameId: '',                          // this game's entry in your games (history.js)
  reviewRun: 0,                        // bumped to cancel a review in progress
  lineRun: 0,                          // bumped to stop a best line being played
};

// The game and the settings survive a reload. So does the engine's last answer
// about the position (S.st), to show the whole game while the engine starts.
const KEY = 'teko-play-v1';
const isState = (st) => typeof st.fen === 'string' && typeof st.status === 'string' && Array.isArray(st.legal) &&
  Array.isArray(st.history) && st.history.every((san) => typeof san === 'string');
try {
  const d = JSON.parse(localStorage.getItem(KEY) || 'null');
  if (d) {
    if (Array.isArray(d.moves)) S.moves = d.moves.filter((m) => typeof m === 'string' && /^[a-h][1-8][a-h][1-8][qrbn]?$/.test(m));
    if (d.color === 'w' || d.color === 'b') S.color = d.color;
    const ok = (sc, v) => v === 0 || (Number.isInteger(v) && v >= sc.min && v < sc.full && v % sc.step === 0);
    if (ok(SCALES.real, d.elo)) S.elo = d.elo;
    if (ok(SCALES.cf, d.cf)) S.cf = d.cf;
    const preset = SCALES.cf.presets.find((p) => p.id === d.level);
    if (d.scale === 'cf' || d.scale === 'real') S.scale = d.scale;
    else if (d.elo > 0 && ok(SCALES.real, d.elo)) S.scale = 'real';  // set on the Elo slider of an earlier version
    else if (preset) S.cf = preset.elo;                              // a level name from an older version
    if (typeof d.defensive === 'boolean') S.defensive = d.defensive;
    if (typeof d.liveRate === 'boolean') S.liveRate = d.liveRate;
    if (typeof d.sound === 'boolean') S.sound = d.sound;
    if (BOARDS.some(([id]) => id === d.board)) S.board = d.board;
    if (PIECE_STYLES.some(([id]) => id === d.pieces)) S.pieces = d.pieces;
    if (['auto', 'light', 'dark'].includes(d.page)) S.page = d.page;
    if (typeof d.setOpen === 'boolean') S.setOpen = d.setOpen;
    if (DEPTH_ORDER.includes(d.reviewDepth)) S.reviewDepth = d.reviewDepth;
    if (typeof d.gameId === 'string') S.gameId = d.gameId;
    if (d.resigned === 'w' || d.resigned === 'b') S.resigned = d.resigned;
    S.flipped = typeof d.flipped === 'boolean' ? d.flipped : S.color === 'b';
    if (d.st && isState(d.st) && d.st.history.length === S.moves.length) S.st = d.st;
    if (d.evalWhite && (Number.isFinite(d.evalWhite.cp) || Number.isFinite(d.evalWhite.mate))) S.evalWhite = d.evalWhite;
  }
} catch (e) {}
if (!S.gameId) S.gameId = newId();
export const save = () => {
  try {
    localStorage.setItem(KEY, JSON.stringify({ moves: S.moves, color: S.color, scale: S.scale, cf: S.cf, elo: S.elo, defensive: S.defensive, liveRate: S.liveRate,
                                               flipped: S.flipped, sound: S.sound, resigned: S.resigned,
                                               board: S.board, pieces: S.pieces, page: S.page, setOpen: S.setOpen,
                                               reviewDepth: S.reviewDepth, gameId: S.gameId, evalWhite: S.evalWhite,
                                               st: S.st && S.st.history.length === S.moves.length ? S.st : null }));
  } catch (e) {}
};

// The board colours, piece style and theme, on the page's root element (index.html
// sets the saved ones before the first paint).
export function applyLooks() {
  const root = document.documentElement;
  root.dataset.board = S.board;
  root.dataset.pieces = S.pieces;
  root.dataset.page = S.page;
}
applyLooks();
