// The coach: a note on each move while moves are rated as you play. Your last
// move gets one (its rating, why, and the better move), and TekoEngine's reply
// too when it stands out (a key moment). While your move is being rated, the
// coach is "typing".
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

import { GOOD, KEY_MOMENTS, RATINGS, TekoReview, WEAK } from './config.js';
import { S } from './state.js';
import { $, esc, motionOff, POP, POP_EASE, ratingIcon } from './ui.js';
import { moveLabel } from './game.js';
import { liveRatings, sideOf } from './ratings.js';

// Your last move gets a note (its rating, why, and the better move), and
// TekoEngine's reply one too when it stands out (a key moment). While your
// move is being rated, the coach is "typing".
let coachKey = '', coachRows = [];
export function coachNote() {
  const lr = liveRatings(), N = S.moves.length, mine = sideOf(N) === S.color ? N : N - 1;
  const say = (k, engine) => {
    const x = lr && lr.grades[k];
    if (!x) return null;
    const G = RATINGS[x.g], prev = lr.plies[k - 1], here = lr.plies[k];
    let why = '';
    try { why = TekoReview.reason(k, lr, lr.plies, S.moves); } catch (e) { why = ''; }
    let text;
    if (engine) {
      text = `<b>TekoEngine's ${esc(moveLabel(k))} is ${G.word}.</b> ` +
        esc(WEAK.includes(x.g) && x.g !== 'miss' ? 'Look for a way to punish it.' : why);
    } else {
      text = `<b>${esc(moveLabel(k))} is ${G.word}.</b> ${esc(why)}` +
        (GOOD.includes(x.g) || here.term || !prev.san ? '' : ' ' + esc(TekoReview.bestNote(k, lr, lr.plies, S.moves)));
    }
    return { g: x.g, html: `<div class="row">${ratingIcon(x.g)}<p>${text}</p></div>` };
  };
  const rows = [];
  if (mine >= 1) {
    rows.push(say(mine, false) || { g: '...', html: '<div class="row"><span class="typing" role="img" aria-label="Rating your move"><i></i><i></i><i></i></span></div>' });
  }
  if (N > mine) {
    const reply = say(N, true);
    if (reply && KEY_MOMENTS.includes(reply.g)) rows.push(reply);
  }
  if (!rows.length) return null;
  return { key: S.moves.join(' ') + '|' + rows.map((r) => r.g).join(','), rows: rows.map((r) => r.html) };
}
// Shows the coach's note: the bubble slides in the first time, then each
// new note fades in row by row, its symbol popping, as the bubble's height
// follows smoothly; it slides away when there is nothing to say.
export function applyCoach(want) {
  const box = $('coach'), bub = $('bubble');
  if (!want) {
    coachKey = '';
    coachRows = [];
    if (box.hidden || box.leaving) return;
    if (motionOff.matches) { box.hidden = true; return; }
    const a = box.animate([{ opacity: 1, transform: 'none' }, { opacity: 0, transform: 'translateY(6px)' }],
                          { duration: 180, easing: 'ease-in', fill: 'forwards' });
    box.leaving = a;
    a.onfinish = () => { if (box.leaving === a) { box.hidden = true; box.leaving = null; a.cancel(); } };
    return;
  }
  if (want.key === coachKey && !box.leaving) return;
  const first = box.hidden || !!box.leaving;
  if (box.leaving) { box.leaving.cancel(); box.leaving = null; }
  coachKey = want.key;
  box.hidden = false;
  const h0 = first ? 0 : bub.offsetHeight, was = coachRows;
  bub.style.minHeight = want.key.endsWith('|...') ? h0 + 'px' : '';  // while it is typing, it keeps the last note's size
  bub.innerHTML = want.rows.join('');
  coachRows = want.rows;
  if (motionOff.matches) return;
  if (first) {
    box.animate([{ opacity: 0, transform: 'translateY(10px) scale(.97)' }, { opacity: 1, transform: 'none' }],
                { duration: 320, easing: 'cubic-bezier(.2,.8,.3,1)' });
  } else {
    const h1 = bub.offsetHeight;
    if (h1 !== h0) bub.animate([{ height: h0 + 'px' }, { height: h1 + 'px' }], { duration: 280, easing: 'cubic-bezier(.3,.7,.3,1)' });
  }
  [...bub.children].forEach((row, i) => {
    if (!first && was[i] === want.rows[i]) return;
    row.animate([{ opacity: 0, transform: 'translateY(4px)' }, { opacity: 1, transform: 'none' }], { duration: 280, easing: 'ease-out' });
    const ri = row.querySelector('.ri');
    if (ri) ri.animate(POP, { duration: 380, delay: 80, easing: POP_EASE, fill: 'backwards' });
  });
}
