// Chess helpers that need no engine: squares, positions, replaying moves,
// and what a premove looks like. Squares are numbered 0 (a1) to 63 (h8).
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

const START = 'rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1';
export const NAMES = { p: 'pawn', n: 'knight', b: 'bishop', r: 'rook', q: 'queen', k: 'king' };
export const VALUE = { p: 1, n: 3, b: 3, r: 5, q: 9 };
export const FULL_SET = { p: 8, n: 2, b: 2, r: 2, q: 1 };
export const FILES = 'abcdefgh';

export const sqName = (i) => FILES[i % 8] + (Math.floor(i / 8) + 1);
export const sqIdx = (s) => FILES.indexOf(s[0]) + 8 * (+s[1] - 1);
export const isWhite = (p) => p === p.toUpperCase();
export const turnAfter = (n) => (n % 2 ? 'b' : 'w');
export const joinKey = (a, b) => (a ? a + ' ' + b : b);
export function parseFen(fen) {
  const b = new Array(64).fill(null);
  fen.split(' ')[0].split('/').forEach((row, i) => {
    let f = 0;
    for (const ch of row) {
      if (ch >= '1' && ch <= '8') f += +ch;
      else b[(7 - i) * 8 + f++] = ch;
    }
  });
  return b;
}
// The board after every move of a game (index 0 is the start position).
export function replay(moves) {
  const boards = [parseFen(START)];
  for (const m of moves) {
    const b = boards[boards.length - 1].slice();
    const from = sqIdx(m.slice(0, 2)), to = sqIdx(m.slice(2, 4)), p = b[from];
    if (!p) { boards.push(b); continue; }
    if ((p === 'K' || p === 'k') && Math.abs(to - from) === 2) {  // castling moves the rook too
      const rf = to > from ? from + 3 : from - 4, rt = to > from ? from + 1 : from - 1;
      b[rt] = b[rf];
      b[rf] = null;
    }
    if ((p === 'P' || p === 'p') && (to - from) % 8 !== 0 && !b[to]) b[to + (p === 'P' ? -8 : 8)] = null;  // en passant
    b[to] = m.length > 4 ? (p === 'P' ? m[4].toUpperCase() : m[4]) : p;
    b[from] = null;
    boards.push(b);
  }
  return boards;
}
// Squares a piece could reach by its pattern alone: the position will change before the premove is played.
export function premoveTargets(from, p) {
  const f0 = FILES.indexOf(from[0]), r0 = +from[1] - 1, t = p.toLowerCase(), white = isWhite(p), out = [];
  const add = (f, r) => { if (f >= 0 && f < 8 && r >= 0 && r < 8 && (f !== f0 || r !== r0)) out.push(FILES[f] + (r + 1)); };
  if (t === 'n') for (const [a, b] of [[1, 2], [2, 1], [2, -1], [1, -2], [-1, -2], [-2, -1], [-2, 1], [-1, 2]]) add(f0 + a, r0 + b);
  if (t === 'k') {
    for (let a = -1; a <= 1; a++) for (let b = -1; b <= 1; b++) add(f0 + a, r0 + b);
    if (f0 === 4 && r0 === (white ? 0 : 7)) { add(6, r0); add(2, r0); }
  }
  if (t === 'p') {
    const dir = white ? 1 : -1;
    add(f0, r0 + dir);
    if (r0 === (white ? 1 : 6)) add(f0, r0 + 2 * dir);
    add(f0 - 1, r0 + dir);
    add(f0 + 1, r0 + dir);
  }
  const rook = [[1, 0], [-1, 0], [0, 1], [0, -1]], bishop = [[1, 1], [1, -1], [-1, 1], [-1, -1]];
  const rays = t === 'r' ? rook : t === 'b' ? bishop : t === 'q' ? rook.concat(bishop) : [];
  for (const [a, b] of rays) for (let k = 1; k < 8; k++) add(f0 + a * k, r0 + b * k);
  return out;
}
// The board as it will look once the premove is played (castling moves the rook; pawns become queens).
export function withPremove(pos, pm) {
  const b = pos.slice(), from = sqIdx(pm.from), to = sqIdx(pm.to), p = b[from];
  if (!p) return b;
  if (p.toUpperCase() === 'K' && Math.abs(to - from) === 2) {
    const rf = to > from ? from + 3 : from - 4, rt = to > from ? from + 1 : from - 1;
    if (b[rf] && b[rf].toUpperCase() === 'R') { b[rt] = b[rf]; b[rf] = null; }
  }
  b[to] = p.toUpperCase() === 'P' && (pm.to[1] === '8' || pm.to[1] === '1') ? (isWhite(p) ? 'Q' : 'q') : p;
  b[from] = null;
  return b;
}
