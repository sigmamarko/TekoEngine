// Every button, setting and key.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

import { BOARDS, PIECE_STYLES } from './config.js';
import { applyLooks, S, save } from './state.js';
import { $, closeModal, motionOff, openModal, phone, pieceSvg } from './ui.js';
import { closeKey, over, scaleOf, shownN, strengthVal } from './game.js';
import { dropReview, keyMoments, ratings, reviewDone } from './ratings.js';
import { sound, unlockAudio } from './sound.js';
import { boardEl, renderBoard, sqEl } from './board.js';
import { renderControls } from './panels.js';
import { renderReview } from './review-card.js';
import { renderAll } from './render.js';
import { copyPgn } from './pgn.js';
import { go, retryAct, showBestLine, startRetry } from './explore.js';
import { clearGames, deleteGame, findGame, renderHistory } from './history.js';
import { liveQueue, sharpen, startReview } from './review.js';
import { getHint, newGame, openGame, resign, setColor, takeBack } from './play.js';

// The review card sits under the board when the page has two columns, and
// after the moves when it has one.
const twoColumns = window.matchMedia('(min-width: 700px)');
const placeReview = () => {
  const card = $('gr');
  if (twoColumns.matches) { if (card.parentElement !== $('playCol')) $('playCol').appendChild(card); }
  else if (card.previousElementSibling !== $('panel')) $('panel').after(card);
};

// ---- settings ----
const pickLook = (field, attr) => (e) => {
  const b = e.target.closest(`[${attr}]`);
  if (!b) return;
  S[field] = b.getAttribute(attr);
  save();
  applyLooks();
  renderControls();
};
// The settings fold behind their heading: open on wide screens and folded
// on phones, unless you chose otherwise.
function setFold(open, animate) {
  const body = $('setBody');
  $('setFold').setAttribute('aria-expanded', open);
  if (body.folding) { body.folding.cancel(); body.folding = null; }
  if (!animate || motionOff.matches) { body.hidden = !open; return; }
  body.hidden = false;
  body.style.overflow = 'hidden';
  const h = body.scrollHeight;
  const a = body.animate(open ? [{ height: '0px', opacity: 0 }, { height: h + 'px', opacity: 1 }] : [{ height: h + 'px', opacity: 1 }, { height: '0px', opacity: 0 }],
                         { duration: open ? 280 : 220, easing: open ? 'cubic-bezier(.3,.7,.3,1)' : 'ease-in' });
  body.folding = a;
  a.onfinish = () => { body.folding = null; body.style.overflow = ''; if (!open) body.hidden = true; };
}
const setStrength = (v) => {
  if (v === strengthVal()) return;
  if (S.scale === 'cf') S.cf = v;
  else S.elo = v;
  save();
  renderAll();
};
const setScale = (scale) => {
  if (scale === S.scale) return;
  S.scale = scale;
  save();
  renderAll();
};
function initSettings() {
  $('boards').innerHTML = BOARDS.map(([id, name]) => `<button role="radio" data-board-opt="${id}" aria-label="${name} board">` +
    `<i data-board="${id}"></i><span>${name}</span></button>`).join('');
  $('pieceStyles').innerHTML = PIECE_STYLES.map(([id, name]) => `<button role="radio" data-pieces-opt="${id}" aria-label="${name} pieces">` +
    `<span class="pp" data-pieces="${id}">${pieceSvg('N')}${pieceSvg('n')}</span><span>${name}</span></button>`).join('');
  $('boards').addEventListener('click', pickLook('board', 'data-board-opt'));
  $('pieceStyles').addEventListener('click', pickLook('pieces', 'data-pieces-opt'));
  $('pageThemes').addEventListener('click', pickLook('page', 'data-page'));
  setFold(S.setOpen === null ? !phone.matches : S.setOpen, false);
  $('setFold').addEventListener('click', () => {
    const open = $('setFold').getAttribute('aria-expanded') !== 'true';
    S.setOpen = open;
    save();
    setFold(open, true);
  });
  $('scaleCf').addEventListener('click', () => setScale('cf'));
  $('scaleReal').addEventListener('click', () => setScale('real'));
  $('levels').addEventListener('click', (e) => {
    const b = e.target.closest('button');
    if (b) setStrength(+b.dataset.elo);
  });
  $('elo').addEventListener('input', (e) => { const v = +e.target.value; setStrength(v >= scaleOf().full ? 0 : v); });
  $('elo').addEventListener('change', () => renderControls());
  $('defensive').addEventListener('change', (e) => { S.defensive = e.target.checked; save(); renderAll(); });
  $('liveRate').addEventListener('change', (e) => { S.liveRate = e.target.checked; save(); renderAll(); liveQueue(); });
  $('asWhite').addEventListener('click', () => setColor('w'));
  $('asBlack').addEventListener('click', () => setColor('b'));
}

// ---- the game's buttons ----
// The board turns around with every piece gliding to its new place.
function flipBoard() {
  const from = new Map();
  if (!motionOff.matches) {
    for (const el of boardEl.querySelectorAll('.sq')) {
      const pc = el.querySelector('.pc:not(.gone)');
      if (pc) from.set(el.dataset.sq, pc.getBoundingClientRect());
    }
  }
  S.flipped = !S.flipped;
  save();
  renderAll();
  for (const [sq, r0] of from) {
    const pc = sqEl(sq) && sqEl(sq).querySelector('.pc:not(.gone)');
    if (!pc) continue;
    const r1 = pc.getBoundingClientRect();
    pc.animate([{ transform: `translate(${r0.left - r1.left}px,${r0.top - r1.top}px)` }, { transform: 'translate(0,0)' }],
               { duration: 460, easing: 'cubic-bezier(.3,.7,.2,1)' });
  }
}
// Resign asks once more: the button turns into "Confirm" for a few seconds.
let resignTimer = 0;
const resetResign = () => {
  clearTimeout(resignTimer);
  $('resign').classList.remove('confirm');
  $('resignLabel').textContent = 'Resign';
};
function initGameButtons() {
  $('resign').addEventListener('click', () => {
    if (!S.ready || over() || !S.moves.length) return;
    if (!$('resign').classList.contains('confirm')) {
      $('resign').classList.add('confirm');
      $('resignLabel').textContent = 'Confirm';
      resignTimer = setTimeout(resetResign, 3500);
      return;
    }
    resetResign();
    resign();
  });
  for (const id of ['newGame', 'again', 'rematch']) $(id).addEventListener('click', () => { resetResign(); newGame(); });
  $('undo').addEventListener('click', () => { resetResign(); takeBack(); });
  $('view').addEventListener('click', () => { S.closed = closeKey(); $('result').hidden = true; });
  $('resCopy').addEventListener('click', copyPgn);
  $('resReview').addEventListener('click', startReview);
  $('copyPgn').addEventListener('click', copyPgn);
  $('pgnClose').addEventListener('click', () => closeModal($('pgnBox')));
  $('pgnBox').addEventListener('click', (e) => { if (e.target === $('pgnBox')) closeModal($('pgnBox')); });
  $('hint').addEventListener('click', getHint);
  $('flip').addEventListener('click', flipBoard);
  $('sound').addEventListener('click', () => {
    S.sound = !S.sound;
    save();
    renderControls();
    if (S.sound) { unlockAudio(); setTimeout(() => sound('move'), 60); }
  });
}

// ---- the review card and the retry buttons ----
// Press or drag along the graph to go through the game.
const graphGo = (e) => {
  const svg = $('grGraph'), r = ratings();
  if (!svg || !r) return;
  const box = svg.getBoundingClientRect(), n = r.w.length - 1;
  const k = Math.round(Math.max(0, Math.min(1, (e.clientX - box.left) / box.width)) * n);
  if (k !== shownN()) go(k);
};
function initReviewCard() {
  $('grStop').addEventListener('click', () => { dropReview(); renderAll(); });
  $('grBody').addEventListener('click', (e) => {
    if (e.target.closest('#grStart')) { startReview(); return; }
    const depth = e.target.closest('[data-depth]');
    if (depth) { S.reviewDepth = depth.dataset.depth; save(); renderReview(); for (const b of $('grDepth').children) b.setAttribute('aria-pressed', b.dataset.depth === S.reviewDepth); return; }
    if (e.target.closest('#grDeeper')) {
      const rv = reviewDone(), gen = S.reviewRun;
      if (rv && !rv.sharp) sharpen(gen, S.reviewDepth).catch(() => { if (gen === S.reviewRun && S.review) { S.review.sharp = null; renderAll(); } });
      return;
    }
    if (e.target.closest('#grRetry')) { startRetry(); return; }
    const nav = e.target.closest('#grPrev, #grNext');
    if (nav) {
      const n = shownN(), list = keyMoments();
      const k = nav.id === 'grNext' ? list.find((x) => x > n) : [...list].reverse().find((x) => x < n);
      if (k !== undefined) go(k);
      return;
    }
    const b = e.target.closest('[data-ply]');
    if (b) go(+b.dataset.ply);
  });
  $('altActs').addEventListener('click', (e) => {
    const b = e.target.closest('[data-act]');
    if (b && b.dataset.act === 'bestline') showBestLine();
    else if (b) retryAct(b.dataset.act);
  });
  $('grBody').addEventListener('pointerdown', (e) => {
    if (e.button !== 0 || !e.target.closest('#grGraph')) return;
    e.preventDefault();
    graphGo(e);
    const up = () => { window.removeEventListener('pointermove', graphGo); window.removeEventListener('pointerup', up); };
    window.addEventListener('pointermove', graphGo);
    window.addEventListener('pointerup', up);
  });
}

// ---- your games ----
function initHistoryDialog() {
  $('historyBtn').addEventListener('click', () => { renderHistory(); openModal($('historyBox')); $('historyClose').focus({ preventScroll: true }); });
  $('historyClose').addEventListener('click', () => closeModal($('historyBox')));
  $('historyBox').addEventListener('click', (e) => {
    if (e.target === $('historyBox')) { closeModal($('historyBox')); return; }
    const open = e.target.closest('[data-open]'), del = e.target.closest('[data-del]');
    if (open) {
      const g = findGame(open.dataset.open);
      if (!g) return;
      if (S.moves.length && !over() && !open.classList.contains('confirm')) {  // a game in progress: ask once more
        open.classList.add('confirm');
        open.textContent = 'Leave this game?';
        setTimeout(() => { open.classList.remove('confirm'); open.textContent = 'Open'; }, 3500);
        return;
      }
      openGame(g);
    } else if (del) deleteGame(del.dataset.del);
  });
  $('histClear').addEventListener('click', () => {
    const b = $('histClear');
    if (!b.classList.contains('confirm')) {
      b.classList.add('confirm');
      b.textContent = 'Clear all games?';
      setTimeout(() => { b.classList.remove('confirm'); b.textContent = 'Clear all'; }, 3500);
      return;
    }
    clearGames();
  });
}

// ---- stepping through the game: buttons, the move list, the keyboard ----
function initNavigation() {
  $('navFirst').addEventListener('click', () => go(0));
  $('navPrev').addEventListener('click', () => go(shownN() - 1));
  $('navNext').addEventListener('click', () => go(shownN() + 1));
  $('navLast').addEventListener('click', () => go(S.moves.length));
  $('live').addEventListener('click', () => go(S.alt ? S.alt.base : S.moves.length));
  $('moves').addEventListener('scroll', (e) => {  // on phones: a soft edge where the strip of moves goes on (style.css)
    const m = e.currentTarget, soft = (px) => Math.max(0, Math.min(20, px)) + 'px';
    m.style.setProperty('--before', soft(m.scrollLeft));
    m.style.setProperty('--after', soft(m.scrollWidth - m.clientWidth - m.scrollLeft));
  }, { passive: true });
  $('moves').addEventListener('click', (e) => {
    const b = e.target.closest('.mv');
    if (b) go(+b.dataset.ply);
  });
  document.addEventListener('keydown', (e) => {
    if (e.key === 'Escape') {
      if (!$('historyBox').hidden) closeModal($('historyBox'));
      else if (!$('pgnBox').hidden) closeModal($('pgnBox'));
      else if (!$('promo').hidden) { $('promo').hidden = true; S.sel = null; renderBoard(); }
      else if (S.sel || S.premove) { S.sel = null; S.premove = null; renderBoard(); }
      return;
    }
    if (e.target.closest && e.target.closest('input, select, textarea')) return;
    if (e.altKey || e.ctrlKey || e.metaKey || !$('pgnBox').hidden || !$('historyBox').hidden) return;
    if (e.key === 'ArrowLeft') { e.preventDefault(); go(shownN() - 1); }
    else if (e.key === 'ArrowRight') { e.preventDefault(); go(shownN() + 1); }
    else if (e.key === 'Home') { e.preventDefault(); go(0); }
    else if (e.key === 'End') { e.preventDefault(); go(S.moves.length); }
  });
}

export function initControls() {
  twoColumns.addEventListener('change', placeReview);
  placeReview();
  initSettings();
  initGameButtons();
  initReviewCard();
  initHistoryDialog();
  initNavigation();
}
