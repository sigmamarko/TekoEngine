// Questions about the game, answered from the state: whose turn it is, how it
// ended, which position is shown, what may be moved, and the chosen strength.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

import { humanLevel, SCALES } from './config.js';
import { isWhite, parseFen, premoveTargets, replay, sqIdx, turnAfter } from './chess.js';
import { S } from './state.js';

// S.st is the engine's answer about a position: {fen, turn, status, legal,
// history (the moves in SAN), check}. It is fresh when it is about S.moves.
export const fresh = () => !!S.st && S.st.history.length === S.moves.length;
export const sanList = () => (S.st ? S.st.history.slice(0, S.moves.length) : []);
export const moveLabel = (k) => `${Math.ceil(k / 2)}${k % 2 ? '.' : '…'} ${sanList()[k - 1] || ''}`;

// The position shown: after n moves of the game (S.view, or the latest).
export const shownN = () => (S.view === null ? S.moves.length : Math.min(S.view, S.moves.length));
export const reviewing = () => S.view !== null && S.view < S.moves.length;

// Names one finished game: its moves and who resigned.
export const closeKey = () => S.moves.join(' ') + '|' + S.resigned;
// How the game ended, for whom and why; null while it goes on.
export function result() {
  if (S.resigned) {
    const winner = S.resigned === 'w' ? 'b' : 'w', you = winner === S.color;
    return { kind: you ? 'you' : 'engine', title: you ? 'You win!' : 'TekoEngine wins',
             text: S.resigned === S.color ? 'You resigned.' : 'TekoEngine resigned.', tag: winner === 'w' ? '1-0' : '0-1' };
  }
  if (!fresh() || S.st.status === 'playing') return null;
  if (S.st.status === 'checkmate') {
    const winner = S.st.turn === 'w' ? 'b' : 'w', you = winner === S.color;
    return { kind: you ? 'you' : 'engine', title: you ? 'You win!' : 'TekoEngine wins',
             text: `Checkmate on move ${Math.ceil(S.moves.length / 2)}.`, tag: winner === 'w' ? '1-0' : '0-1' };
  }
  const why = {
    stalemate: 'Stalemate: no legal move, but no check either.',
    threefold: 'The same position came up three times.',
    fifty: 'Fifty moves passed without a capture or a pawn move.',
    material: 'Neither side has enough material left to mate.',
  };
  return { kind: 'draw', title: 'Draw', text: why[S.st.status] || 'The game is drawn.', tag: '1/2-1/2' };
}
export const over = () => !!result();

// S.alt = {base, line, mode}: moves played on the board from position `base`
// of the game, to explore ('explore') or to answer a retry ('retry'). S.pos
// holds the legal moves of the position on the board.
export const analysisMode = () => !!S.alt || (S.ready && over());
export const posMoves = () => (S.alt ? S.moves.slice(0, S.alt.base).concat(S.alt.line) : S.moves.slice(0, shownN()));
export const posKey = () => posMoves().join(' ');
export const posFresh = () => !!S.pos && S.pos.key === posKey();
function canAnalyse() {
  if (!S.ready || S.busy || !posFresh() || S.pos.st.status !== 'playing') return false;
  if (S.alt && S.alt.mode === 'retry') return !S.retry.busy && S.retry.state === 'ask' && S.pos.st.turn === S.color;
  return true;
}
// The engine's best lines, by position (explore.js works them out).
export const linesCache = new Map();

// What may be moved now, in the game or while exploring.
export const myTurn = () => (analysisMode() ? canAnalyse()
  : S.ready && !S.busy && fresh() && !over() && !reviewing() && turnAfter(S.moves.length) === S.color);
export const legal = () => (analysisMode() ? (posFresh() ? S.pos.st.legal : []) : fresh() ? S.st.legal : []);
const targetsFrom = (from) => legal().filter((m) => m.uci.startsWith(from)).map((m) => m.uci.slice(2, 4));
export const isMine = (p) => !!p && (analysisMode() ? posFresh() && isWhite(p) === (S.pos.st.turn === 'w') : isWhite(p) === (S.color === 'w'));
export const liveBoard = () => (fresh() ? parseFen(S.st.fen) : replay(S.moves)[S.moves.length]);
export function shownBoard() {
  if (S.alt) return replay(posMoves()).pop();
  const n = shownN();
  return n === S.moves.length ? liveBoard() : replay(S.moves)[n];
}

// Premoves: one move queued while TekoEngine thinks.
export const canPremove = () => !analysisMode() && S.ready && S.busy && fresh() && !over() && !reviewing() && turnAfter(S.moves.length) !== S.color;
// Where the selected piece may go now: legal moves on your turn, pattern squares for a premove.
export function targetsFor(from) {
  const board = analysisMode() ? shownBoard() : liveBoard(), p = board[sqIdx(from)];
  if (!isMine(p)) return [];
  if (myTurn()) return targetsFrom(from);
  return canPremove() ? premoveTargets(from, p).filter((s) => !isMine(board[sqIdx(s)])) : [];
}

// ---- the chosen strength (config.js has the two scales) ----
export const scaleOf = () => SCALES[S.scale];
export const strengthVal = () => (S.scale === 'cf' ? S.cf : S.elo);
export const strengthName = () => {
  const v = strengthVal();
  return !v ? 'Full strength' : S.scale === 'cf' ? `${v} · Chess.com feel` : `${v} Elo · Real feel`;
};
export const strengthDesc = () => {
  const v = strengthVal();
  if (!v) return 'Thinks for 3 seconds a move: its full strength, about 3,100 Elo.';
  if (S.scale === 'real') return `Plays at about ${v} Elo on Stockfish's rating scale: it thinks briefly and now and then picks a weaker move.`;
  const style = v <= 1000 ? 'natural-looking moves, but it hangs pieces and misses threats'
    : v <= 1600 ? 'sensible moves, with the odd blunder and missed tactic'
    : 'solid moves that still miss a deeper tactic now and then';
  return `Meant to feel like an online player rated about ${v} on Chess.com: ${style}, as people at that level do. An estimate, not an official rating.`;
};
// What the engine is asked to play: a Real-feel Elo, or a human-like level.
export const engineArgs = () => {
  const v = strengthVal();
  if (!v) return { elo: 0, human: -100 };
  return S.scale === 'cf' ? { elo: 0, human: humanLevel(v) } : { elo: v, human: -100 };
};
