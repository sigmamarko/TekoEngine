// Page helpers: elements, drawings and symbols, texts, notes and dialogs.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

import { isWhite } from './chess.js';

export const $ = (id) => document.getElementById(id);
export const esc = (s) => String(s).replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
export const motionOff = window.matchMedia('(prefers-reduced-motion: reduce)');
export const phone = window.matchMedia('(max-width: 699px)');  // the one-column layout: a move strip, folded settings
export const sleep = (ms) => new Promise((ok) => setTimeout(ok, ms));

// Drawings: pieces, the result card's icons, the sound button
export const pieceSvg = (p, cls = '') =>
  `<svg class="pc ${isWhite(p) ? 'w' : 'b'}${cls}" viewBox="0 0 100 100" aria-hidden="true"><use href="#p-${p.toUpperCase()}"/></svg>`;
export const SOUND_ON = '<path d="M11 5 6 9H3v6h3l5 4z"/><path d="M15.5 8.5a5 5 0 0 1 0 7"/><path d="M18.5 5.5a9 9 0 0 1 0 13"/>';
export const SOUND_OFF = '<path d="M11 5 6 9H3v6h3l5 4z"/><path d="m16 9 5 6"/><path d="m21 9-5 6"/>';
export const ICONS = {
  you: '<svg viewBox="0 0 24 24" class="ico crown"><path d="M3 18h18l-1.6-9.5-4.9 3.9L12 5l-2.5 7.4-4.9-3.9z"/><path d="M4 21h16"/></svg>',
  engine: '<svg viewBox="0 0 48 48"><use href="#mark"/></svg>',
  draw: '<span class="half">½</span>',
};

// Rating symbols, one for every rating: a circle in the rating's colour
// (.q-*) with a glyph. Text glyphs come from CSS (data-g), so they stay out
// of the move text; the others are small drawings.
const GLYPH_TEXT = { brilliant: '!!', great: '!', inaccuracy: '?!', mistake: '?', blunder: '??' };
const GLYPH_SVG = {
  best: '<path d="M12 2.6l2.75 5.6 6.15.9-4.45 4.3 1.05 6.1L12 16.6l-5.5 2.9 1.05-6.1L3.1 9.1l6.15-.9z"/>',
  excellent: '<path d="M3.5 11h3.3v9H3.5zM8.8 20v-9l3.6-6.6c.9-1.6 3.3-.8 3 1L14.8 9.5H19c1.3 0 2.2 1.2 2 2.4l-1.2 6.4c-.2 1-1 1.7-2 1.7z"/>',
  good: '<path class="s" d="M5.2 12.6l4.3 4.2 9.3-9.6"/>',
  book: '<path d="M12 7.4C9.6 5.6 6.4 5 3 5.4v13c3.4-.4 6.6.2 9 2 2.4-1.8 5.6-2.4 9-2v-13c-3.4-.4-6.6.2-9 2z"/><path class="sp" d="M12 7.8v12.1"/>',
  forced: '<path class="s" d="M4.5 12h13M13 6.5l5.5 5.5-5.5 5.5"/>',
  miss: '<path class="s" d="M7 7l10 10M17 7 7 17"/>',
};
export const ratingIcon = (g) => `<span class="ri q-${g}" aria-hidden="true"` +
  (GLYPH_TEXT[g] ? ` data-g="${GLYPH_TEXT[g]}"></span>` : `><svg viewBox="0 0 24 24">${GLYPH_SVG[g]}</svg></span>`);

// A symbol pops in: from small, a little past full size, then settling.
export const POP = [{ opacity: 0, transform: 'scale(.3)' }, { opacity: 1, transform: 'scale(1.14)', offset: 0.6 }, { opacity: 1, transform: 'scale(1)' }];
export const POP_EASE = 'cubic-bezier(.3,.7,.4,1)';

// A text is gathered first (sink) and written only where it changed (put),
// so nothing in a card restarts or flickers on a redraw.
export const sink = () => ({ textContent: '', innerHTML: null });
export function put(el, v) {
  if (v.innerHTML !== null) {
    if (el.htmlKey !== v.innerHTML) { el.innerHTML = v.innerHTML; el.htmlKey = v.innerHTML; }
  } else if (el.htmlKey !== undefined || el.textContent !== v.textContent) {
    el.textContent = v.textContent;
    el.htmlKey = undefined;
  }
}

// A short note at the bottom of the page.
let toastTimer = 0;
export function toast(text) {
  const t = $('toast');
  t.textContent = text;
  t.hidden = false;
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => { t.hidden = true; }, 2400);
}

// Dialogs fade in and out.
export function openModal(el) {
  el.hidden = false;
  if (!motionOff.matches) {
    el.animate([{ opacity: 0 }, { opacity: 1 }], { duration: 180, easing: 'ease-out' });
    el.firstElementChild.animate([{ opacity: 0, transform: 'translateY(12px) scale(.98)' }, { opacity: 1, transform: 'none' }],
                                 { duration: 260, easing: 'cubic-bezier(.2,.8,.3,1)' });
  }
}
export function closeModal(el) {
  if (el.hidden) return;
  if (motionOff.matches) { el.hidden = true; return; }
  el.animate([{ opacity: 1 }, { opacity: 0 }], { duration: 160, easing: 'ease-in' }).onfinish = () => { el.hidden = true; };
}
