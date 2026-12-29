// Draws the board: squares, pieces and how they glide, the rating symbol,
// arrows, confetti.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

import { ARROW, BETTER_ARROW, GOOD, HINT_ARROW } from './config.js';
import { FILES, isWhite, joinKey, NAMES, replay, sqIdx, sqName, turnAfter, withPremove } from './chess.js';
import { S } from './state.js';
import { $, motionOff, pieceSvg, POP, POP_EASE, ratingIcon } from './ui.js';
import {
  analysisMode, canPremove, fresh, isMine, linesCache, myTurn, over, posFresh, posKey, posMoves, reviewing, sanList,
  shownBoard, shownN, targetsFor
} from './game.js';
import { rating, reviewDone } from './ratings.js';
import { sound } from './sound.js';

export const boardEl = $('board');
// What the pointer is doing on the board: input.js and the game flow set it,
// the board draws it.
export const hand = {
  drag: null,   // the piece being dragged: {from, el, size, hover, moved, ...}
  arrow: null,  // the arrow being drawn with a right-drag: {from, to, mod}
  ghost: null,  // a dropped piece, kept on its new square until the board shows the move
  dropped: '',  // a move just made by dragging: already in place, so it doesn't slide
};
export const marks = { squares: new Map(), arrows: new Map() };
export const sqEl = (name) => boardEl.querySelector(`[data-sq="${name}"]`);
export function hideOrigin() {
  const pc = sqEl(hand.drag.from) && sqEl(hand.drag.from).querySelector('.pc:not(.gone)');
  if (pc) pc.classList.add('lift');
}

// The 64 squares are built once and then updated in place: a render touches
// only the squares whose highlight, label or piece changed, so a piece still
// sliding, or a captured piece still fading, is never cut short, and the
// highlights fade in and out (CSS transitions).
let shown = { n: -1, key: '' };  // what the board showed last, to slide one-move steps
let landAt = 0;                   // when the piece sliding now lands (performance.now())
const squares = [];               // the square elements, in screen order
function boardSquares() {
  if (!squares.length) {
    for (let v = 0; v < 64; v++) {
      const el = document.createElement('div');
      el.k = {};  // what the square shows now: name, classes, style, label, piece
      if (v % 8 === 0) el.rk = el.appendChild(Object.assign(document.createElement('span'), { className: 'rk' }));
      if (v >= 56) el.fl = el.appendChild(Object.assign(document.createElement('span'), { className: 'fl' }));
      squares.push(el);
    }
    boardEl.replaceChildren(...squares);
  }
  return squares;
}
export function renderBoard() {
  const n = shownN(), live = n === S.moves.length && !S.alt;
  const real = shownBoard(), pm = live && !analysisMode() ? S.premove : null;
  const pos = pm ? withPremove(real, pm) : real;
  const seq = S.alt ? posMoves() : S.moves.slice(0, n);
  const last = seq.length ? seq[seq.length - 1] : '';
  const check = S.alt ? posFresh() && S.pos.st.check : live ? fresh() && S.st.check : /[+#]$/.test(sanList()[n - 1] || '');
  const kingIdx = check ? real.indexOf(turnAfter(n) === 'w' ? 'K' : 'k') : -1;
  const interactive = myTurn() || canPremove();
  if (S.sel && (!interactive || !isMine(real[sqIdx(S.sel)]))) S.sel = null;
  const targets = S.sel ? targetsFor(S.sel) : [];
  const els = boardSquares();
  for (let row = 0; row < 8; row++) {
    for (let col = 0; col < 8; col++) {
      const r = S.flipped ? row : 7 - row, f = S.flipped ? 7 - col : col, i = r * 8 + f, name = sqName(i), p = pos[i] || '';
      const cls = ['sq', (r + f) % 2 ? 'l' : 'd'];
      if (pm && (name === pm.from || name === pm.to)) cls.push('pre');
      else if (last && (name === last.slice(0, 2) || name === last.slice(2, 4))) cls.push('last');
      if (name === S.sel) cls.push('sel');
      if (i === kingIdx) cls.push('check');
      if (targets.includes(name)) cls.push(p ? 'cap' : 'tgt');
      if (interactive && isMine(p)) cls.push('mine');
      if (hand.drag && hand.drag.hover === name) cls.push('hov');
      const mk = marks.squares.get(name);
      if (mk) cls.push('mk');
      const el = els[row * 8 + col], k = el.k, c = cls.join(' '), style = mk ? `--mk:${mk}` : '';
      const label = name + (p ? `, ${isWhite(p) ? 'white' : 'black'} ${NAMES[p.toLowerCase()]}` : '');
      if (k.name !== name) {
        k.name = el.dataset.sq = name;
        if (el.rk) el.rk.textContent = r + 1;
        if (el.fl) el.fl.textContent = FILES[f];
      }
      if (k.cls !== c) el.className = k.cls = c;
      if (k.style !== style) el.style.cssText = k.style = style;
      if (k.label !== label) el.setAttribute('aria-label', k.label = label);
      if (k.piece !== p) {
        if (el.pc) el.pc.remove();
        el.pc = null;
        if (p) { el.insertAdjacentHTML('beforeend', pieceSvg(p)); el.pc = el.lastElementChild; }
        k.piece = p;
      }
    }
  }
  $('frame').classList.toggle('flipped', S.flipped);
  $('frame').classList.toggle('review', !!S.alt || (!live && !over()));  // a ring: not the position you play from

  const key = seq.join(' '), len = seq.length;
  if (shown.n >= 0 && !motionOff.matches) {
    if (len === shown.n + 1 && key === joinKey(shown.key, seq[len - 1])) {
      if (hand.dropped !== seq[len - 1]) animateMove(seq[len - 1], replay(seq.slice(0, len - 1)).pop(), false);
    } else if (len === shown.n - 1) {
      const undone = shown.key.split(' ').pop();
      if (shown.key === joinKey(key, undone)) animateMove(undone, pos, true);
    }
  }
  hand.dropped = '';
  shown = { n: len, key };
  if (hand.drag) hideOrigin();  // a piece is being dragged while the board updates (the engine moved)
  else for (const pc of boardEl.querySelectorAll('.pc.lift')) pc.classList.remove('lift');
  if (hand.ghost) { hand.ghost.remove(); hand.ghost = null; }
  renderBadge(S.alt ? null : rating(n), last, n, live);
  renderArrows();
}

// Slides the moved piece (and the castling rook); fades out a captured piece.
// `before` is the board before the move.
function animateMove(m, before, backward) {
  const from = m.slice(0, 2), to = m.slice(2, 4), p = before[sqIdx(from)];
  const pairs = [[from, to]];
  if (p && p.toUpperCase() === 'K' && Math.abs(sqIdx(to) - sqIdx(from)) === 2) {
    const r = from[1];
    pairs.push(sqIdx(to) > sqIdx(from) ? ['h' + r, 'f' + r] : ['a' + r, 'd' + r]);
  }
  let ms = 0;
  for (const [a, b] of pairs) ms = Math.max(ms, backward ? slide(b, a) : slide(a, b));
  if (backward) return;
  if (before[sqIdx(to)]) fade(to, before[sqIdx(to)], ms * 0.55);
  else if (p && p.toUpperCase() === 'P' && from[0] !== to[0]) fade(to[0] + from[1], before[sqIdx(to[0] + from[1])], ms * 0.55);
}
// Slides the piece now on square b from square a, floating in and settling
// softly; longer moves take a little longer (0.25 to 0.45 s). Returns the
// duration in milliseconds.
export function slide(a, b) {
  const ea = boardEl.querySelector(`[data-sq="${a}"]`), eb = boardEl.querySelector(`[data-sq="${b}"]`);
  const pc = eb && eb.querySelector('.pc:not(.gone)');
  if (!ea || !pc) return 0;
  const ra = ea.getBoundingClientRect(), rb = eb.getBoundingClientRect();
  const dx = ra.left - rb.left, dy = ra.top - rb.top, dist = Math.hypot(dx, dy) / Math.max(1, rb.width);
  const ms = Math.round(Math.min(450, 230 + 32 * dist));
  pc.classList.add('moving');
  const anim = pc.animate([{ transform: `translate(${dx}px,${dy}px)` }, { transform: 'translate(0,0)' }],
                          { duration: ms, easing: 'cubic-bezier(.3,.45,.2,1)' });
  anim.onfinish = anim.oncancel = () => pc.classList.remove('moving');
  landAt = performance.now() + ms;
  return ms;
}
// A captured piece stays until the capturing piece arrives, then fades out.
function fade(sq, piece, delay) {
  const el = boardEl.querySelector(`[data-sq="${sq}"]`);
  if (!el || !piece) return;
  el.insertAdjacentHTML('afterbegin', pieceSvg(piece, ' gone'));
  const ghost = el.firstElementChild;
  ghost.style.animationDelay = Math.round(delay || 0) + 'ms';
  ghost.addEventListener('animationend', () => ghost.remove(), { once: true });
  setTimeout(() => ghost.remove(), (delay || 0) + 700);  // also when animations are off
}
// The rating of the move shown, as a symbol on the corner of the square the
// piece went to. A new one pops in once the piece has landed, and the one
// it replaces shrinks away. During the game, with live rating on, a
// brilliant or great move chimes and a blunder sounds low.
let badgeEl = null;
function renderBadge(rated, last, n, live) {
  const to = rated && last ? last.slice(2, 4) : '', key = to ? `${n}:${last}:${rated.g}` : '';
  if (badgeEl && badgeEl.dataset.k === key) { placeBadge(badgeEl, to); return; }
  if (badgeEl) {
    const old = badgeEl;
    badgeEl = null;
    if (motionOff.matches) old.remove();
    else old.animate([{ opacity: 1, transform: 'scale(1)' }, { opacity: 0, transform: 'scale(.5)' }],
                     { duration: 170, easing: 'ease-in', fill: 'forwards' }).onfinish = () => old.remove();
  }
  if (!key) return;
  $('badges').insertAdjacentHTML('beforeend', ratingIcon(rated.g));
  badgeEl = $('badges').lastElementChild;
  badgeEl.dataset.k = key;
  badgeEl.dataset.sq = to;
  placeBadge(badgeEl, to);
  const wait = motionOff.matches ? 0 : Math.max(0, landAt - performance.now());
  if (!motionOff.matches) badgeEl.animate(POP, { duration: 380, delay: wait, easing: POP_EASE, fill: 'backwards' });
  if (live && S.liveRate && !reviewDone()) {
    const tone = { brilliant: 'shine', great: 'great', blunder: 'blunder' }[rated.g];
    if (tone) setTimeout(() => sound(tone), wait + 40);
  }
}
// Near the top right corner of the square, inside the board on its edges.
function placeBadge(el, sq) {
  if (!sq) return;
  const [cx, cy] = centre(sq);  // the square's centre, in board units (0 to 8)
  el.dataset.sq = sq;
  el.style.left = Math.min(97.2, (cx + 0.36) * 12.5) + '%';
  el.style.top = Math.max(2.8, (cy - 0.36) * 12.5) + '%';
}
// Confetti over the result card when you win.
export function celebrate() {
  if (motionOff.matches) return;
  const host = $('result'), colors = ['#ff8a5c', '#ffd24d', '#7fd36b', '#63a4f4', '#f4f1e6', '#2fd0b5'];
  for (let i = 0; i < 36; i++) {
    const c = document.createElement('i');
    c.className = 'confetti';
    c.style.background = colors[i % colors.length];
    host.appendChild(c);
    const a = Math.random() * Math.PI * 2, d = 110 + Math.random() * 190;
    c.animate([
      { transform: 'translate(-50%,-50%) rotate(0)', opacity: 1 },
      { transform: `translate(calc(-50% + ${Math.cos(a) * d}px),calc(-50% + ${Math.sin(a) * d + 90}px)) rotate(${(Math.random() - 0.5) * 900}deg)`, opacity: 0 },
    ], { duration: 1100 + Math.random() * 600, easing: 'cubic-bezier(.15,.7,.3,1)' }).onfinish = () => c.remove();
  }
}
// A quick glow (right) or shake (wrong) of the board, for retries.
export function flash(kind) {
  const w = boardEl.closest('.boardwrap');
  w.classList.remove('ok', 'no');
  void w.offsetWidth;
  w.classList.add(kind);
  setTimeout(() => w.classList.remove(kind), 800);
}

const r3 = (v) => Math.round(v * 1000) / 1000;
const centre = (s) => {
  const f = FILES.indexOf(s[0]), r = +s[1] - 1;
  return S.flipped ? [7 - f + 0.5, r + 0.5] : [f + 0.5, 7 - r + 0.5];
};
// An arrow between square centres, in board units (the overlay is 8 x 8).
// Knight moves get an L-shaped arrow: the long leg first.
function arrowSvg(from, to, color, cls) {
  const [x1, y1] = centre(from), [x2, y2] = centre(to);
  const adx = Math.abs(x2 - x1), ady = Math.abs(y2 - y1);
  const pts = [[x1, y1]];
  if ((adx === 1 && ady === 2) || (adx === 2 && ady === 1)) pts.push(ady === 2 ? [x1, y2] : [x2, y1]);
  const [px, py] = pts[pts.length - 1];
  const len = Math.hypot(x2 - px, y2 - py), ux = (x2 - px) / len, uy = (y2 - py) / len;
  const tx = x2 - ux * 0.1, ty = y2 - uy * 0.1, bx = tx - ux * 0.42, by = ty - uy * 0.42, nx = -uy * 0.28, ny = ux * 0.28;
  pts.push([bx, by]);
  return `<g opacity=".82"${cls ? ` class="${cls}"` : ''}><polyline points="${pts.map(([x, y]) => r3(x) + ',' + r3(y)).join(' ')}" fill="none" stroke="${color}" ` +
    `stroke-width=".19" stroke-linejoin="round"/><polygon points="${r3(tx)},${r3(ty)} ${r3(bx + nx)},${r3(by + ny)} ${r3(bx - nx)},${r3(by - ny)}" fill="${color}"/></g>`;
}
// The arrows on the board, by key: a new one fades in, one no longer wanted
// fades out; the arrow being drawn with a right-drag follows the pointer.
const arrowEls = new Map();
let drawnKey = '';  // the arrow drawn last with a right-drag: it stays as it is when the drag ends
const svgNode = (markup) => {
  const t = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
  t.innerHTML = markup;
  return t.firstElementChild;
};
export function renderArrows() {
  const h = S.hint, list = [];
  if (h && h.key === S.moves.join(' ') && !reviewing() && !over()) list.push([h.uci, HINT_ARROW]);
  const n = shownN(), rv = reviewDone(), rated = S.alt || !rv ? null : rating(n), before = rated ? rv.plies[n - 1] : null;
  if (rated && !GOOD.includes(rated.g) && before.best) list.push([before.best, BETTER_ARROW]);
  const top = S.alt && S.alt.mode === 'explore' ? linesCache.get(posKey()) : null;
  if (top && top.ok && !top.terminal && top.best) list.push([top.best, HINT_ARROW]);
  for (const [k, c] of marks.arrows) list.push([k, c]);
  const svg = $('arrows'), want = new Map(list.map(([m, c]) => [m.slice(0, 4) + c + (S.flipped ? '/f' : ''), [m, c]]));
  for (const [k, g] of arrowEls) {
    if (want.has(k)) continue;
    arrowEls.delete(k);
    g.classList.add('out');
    if (motionOff.matches) g.remove();
    else g.animate([{ opacity: 0.82 }, { opacity: 0 }], { duration: 170, easing: 'ease-in', fill: 'forwards' }).onfinish = () => g.remove();
  }
  const drawing = svg.querySelector('.rdrag');
  if (drawing) drawing.remove();
  for (const [k, [m, c]] of want) {
    if (arrowEls.has(k)) continue;
    const g = svgNode(arrowSvg(m.slice(0, 2), m.slice(2, 4), c));
    svg.appendChild(g);
    arrowEls.set(k, g);
    if (!motionOff.matches && m.slice(0, 4) + c !== drawnKey) g.animate([{ opacity: 0 }, { opacity: 0.82 }], { duration: 240, easing: 'ease-out' });
  }
  drawnKey = '';
  if (hand.arrow && hand.arrow.to !== hand.arrow.from) {
    svg.appendChild(svgNode(arrowSvg(hand.arrow.from, hand.arrow.to, ARROW[hand.arrow.mod], 'rdrag')));
    drawnKey = hand.arrow.from + hand.arrow.to + ARROW[hand.arrow.mod];
  }
}
