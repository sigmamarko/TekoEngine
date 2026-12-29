// Moves by mouse, finger or pen. Press a piece and it jumps under the pointer;
// release it on a square to move, or anywhere else and it flies back. Or click
// a piece and then a square. While TekoEngine thinks, the same gestures queue a
// premove. Right-click marks a square, right-drag draws an arrow, a left click
// clears them.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

import { ARROW, MARK } from './config.js';
import { FILES, sqIdx } from './chess.js';
import { S } from './state.js';
import { $, motionOff, pieceSvg } from './ui.js';
import { analysisMode, canPremove, isMine, liveBoard, myTurn, reviewing, shownBoard, targetsFor } from './game.js';
import { sound, unlockAudio } from './sound.js';
import { boardEl, hand, hideOrigin, marks, renderArrows, renderBoard, slide, sqEl } from './board.js';
import { renderStatus } from './status.js';
import { go } from './explore.js';
import { tryMove } from './play.js';

const modKey = (e) => (e.shiftKey ? 'shift' : e.ctrlKey || e.metaKey ? 'ctrl' : e.altKey ? 'alt' : 'none');
function squareAt(x, y) {
  const r = boardEl.getBoundingClientRect();
  if (x < r.left || y < r.top || x >= r.right || y >= r.bottom) return null;
  const col = Math.min(7, Math.floor(((x - r.left) / r.width) * 8)), row = Math.min(7, Math.floor(((y - r.top) / r.height) * 8));
  return FILES[S.flipped ? 7 - col : col] + (S.flipped ? row + 1 : 8 - row);
}
function setHover(name) {
  if (hand.drag.hover === name) return;
  if (hand.drag.hover && sqEl(hand.drag.hover)) sqEl(hand.drag.hover).classList.remove('hov');
  hand.drag.hover = name;
  if (name && sqEl(name)) sqEl(name).classList.add('hov');
}
const placeGhost = (d, x, y) => { d.el.style.transform = `translate(${x - d.size / 2}px,${y - d.size / 2}px) scale(${d.scale})`; };

function startDrag(e, from, p, wasSelected) {
  const size = boardEl.getBoundingClientRect().width / 8;
  const el = document.createElement('div');
  el.className = 'ghost';
  el.style.width = el.style.height = size + 'px';
  el.innerHTML = pieceSvg(p);
  document.body.appendChild(el);
  hand.drag = { from, el, size, wasSelected, x: e.clientX, y: e.clientY, moved: false, hover: null, scale: e.pointerType === 'touch' ? 1.35 : 1 };
  placeGhost(hand.drag, e.clientX, e.clientY);
  hideOrigin();
  document.body.classList.add('dragging');
  try { boardEl.setPointerCapture(e.pointerId); } catch (err) {}
}

function endDrag(e, cancelled) {
  const d = hand.drag;
  hand.drag = null;
  document.body.classList.remove('dragging');
  if (d.hover && sqEl(d.hover)) sqEl(d.hover).classList.remove('hov');
  const to = cancelled ? null : squareAt(e.clientX, e.clientY);
  if (!cancelled && (!d.moved || to === d.from)) {  // a click on the piece: it stays selected
    d.el.remove();
    if (d.wasSelected && !d.moved) S.sel = null;   // a second click on the same piece drops it
    renderBoard();
    return;
  }
  if (to && to !== d.from) {
    hand.ghost = d.el;
    if (commit(d.from, to, true)) {
      if (hand.ghost === d.el && sqEl(to)) {  // settle on the square until the board shows the move
        const r = sqEl(to).getBoundingClientRect();
        d.el.style.transform = `translate(${r.left}px,${r.top}px)`;
        setTimeout(() => { if (hand.ghost === d.el) { d.el.remove(); hand.ghost = null; } }, 1500);
      }
      return;
    }
    hand.ghost = null;
    sound('illegal');
  }
  flyBack(d);
}

// A piece dropped on a square it cannot go to returns to where it was.
function flyBack(d) {
  const home = sqEl(d.from);
  if (!home || motionOff.matches) { d.el.remove(); renderBoard(); return; }
  const r = home.getBoundingClientRect();
  d.el.classList.add('back');
  d.el.style.transform = `translate(${r.left}px,${r.top}px)`;
  setTimeout(() => {
    d.el.remove();
    if (hand.drag && hand.drag.from === d.from) return;
    const pc = sqEl(d.from) && sqEl(d.from).querySelector('.pc.lift');
    if (pc) pc.classList.remove('lift');
  }, 180);
}

// Makes the move from -> to, or queues it as a premove while the engine thinks.
function commit(from, to, viaDrag) {
  if (myTurn()) return tryMove(from, to, viaDrag);
  if (!canPremove() || !targetsFor(from).includes(to)) return false;
  S.premove = { from, to };
  S.sel = null;
  sound('premove');
  renderBoard();
  if (!viaDrag && !motionOff.matches) slide(from, to);
  return true;
}

// Right-click: the first one drops a premove; otherwise it marks a square or, dragged, draws an arrow.
function startMark(e) {
  e.preventDefault();
  if (hand.drag) return;
  if (S.premove) { S.premove = null; S.sel = null; renderBoard(); return; }
  if (S.sel) { S.sel = null; renderBoard(); }
  const name = squareAt(e.clientX, e.clientY);
  if (!name) return;
  hand.arrow = { from: name, to: name, mod: modKey(e) };
  try { boardEl.setPointerCapture(e.pointerId); } catch (err) {}
}
function endMark(e) {
  const r = hand.arrow;
  hand.arrow = null;
  const to = squareAt(e.clientX, e.clientY) || r.to;
  const toggle = (map, key, color) => (map.get(key) === color ? map.delete(key) : map.set(key, color));
  if (to === r.from) toggle(marks.squares, r.from, MARK[r.mod]);
  else toggle(marks.arrows, r.from + to, ARROW[r.mod]);
  renderBoard();
}

export function initInput() {
  boardEl.addEventListener('pointerdown', (e) => {
    if (S.alt && S.alt.auto) { S.lineRun++; S.alt.auto = false; renderStatus(); }  // you take over from the best line
    if (e.button === 2) { startMark(e); return; }
    if (e.button !== 0 || hand.drag || hand.arrow) return;
    const name = squareAt(e.clientX, e.clientY);
    if (!name) return;
    if (marks.squares.size || marks.arrows.size) { marks.squares.clear(); marks.arrows.clear(); renderBoard(); }
    if (reviewing() && !analysisMode()) { go(S.moves.length); return; }
    if (!myTurn() && !canPremove()) return;
    if (S.sel && S.sel !== name && targetsFor(S.sel).includes(name)) { commit(S.sel, name, false); return; }
    S.premove = null;  // a new press replaces a queued premove
    const p = (analysisMode() ? shownBoard() : liveBoard())[sqIdx(name)];
    if (!isMine(p)) { S.sel = null; renderBoard(); return; }
    const wasSelected = S.sel === name;
    S.sel = name;
    renderBoard();
    startDrag(e, name, p, wasSelected);
  });
  boardEl.addEventListener('pointermove', (e) => {
    if (hand.arrow) {
      const to = squareAt(e.clientX, e.clientY);
      if (to && to !== hand.arrow.to) { hand.arrow.to = to; renderArrows(); }
      return;
    }
    if (!hand.drag) return;
    if (!hand.drag.moved && Math.hypot(e.clientX - hand.drag.x, e.clientY - hand.drag.y) > 4) hand.drag.moved = true;
    placeGhost(hand.drag, e.clientX, e.clientY);
    if (hand.drag.moved) setHover(squareAt(e.clientX, e.clientY));
  });
  boardEl.addEventListener('pointerup', (e) => {
    if (hand.arrow) { if (e.button === 2) endMark(e); return; }
    if (hand.drag) endDrag(e, false);
  });
  boardEl.addEventListener('pointercancel', (e) => {
    if (hand.arrow) { hand.arrow = null; renderArrows(); }
    if (hand.drag) endDrag(e, true);
  });
  $('frame').addEventListener('contextmenu', (e) => e.preventDefault());
  document.addEventListener('pointerdown', unlockAudio, true);  // the first tap starts the sound
}
