// Draws what surrounds the board: the player bars, the move list, the
// evaluation bar, and the settings and buttons.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

import { RATINGS } from './config.js';
import { FULL_SET, isWhite, turnAfter, VALUE } from './chess.js';
import { S } from './state.js';
import { $, motionOff, phone, pieceSvg, POP, POP_EASE, ratingIcon, SOUND_OFF, SOUND_ON } from './ui.js';
import {
  analysisMode, fresh, linesCache, myTurn, over, posKey, reviewing, sanList, scaleOf, shownBoard, shownN, strengthDesc,
  strengthName, strengthVal
} from './game.js';
import { rating, ratings, reviewDone } from './ratings.js';

// The bars above and below the board: names, captured pieces, thinking.
export function renderPlayers() {
  const pos = shownBoard();
  const count = { w: { p: 0, n: 0, b: 0, r: 0, q: 0, k: 0 }, b: { p: 0, n: 0, b: 0, r: 0, q: 0, k: 0 } };
  for (const p of pos) if (p) count[isWhite(p) ? 'w' : 'b'][p.toLowerCase()]++;
  const material = (c) => Object.keys(VALUE).reduce((s, t) => s + VALUE[t] * count[c][t], 0);
  const taken = (c) => {  // the opponent's pieces that are gone, and the material lead
    const o = c === 'w' ? 'b' : 'w';
    let html = '';
    for (const t of ['p', 'n', 'b', 'r', 'q']) {
      const k = Math.max(0, FULL_SET[t] - count[o][t]);
      if (k) html += '<span class="grp">' + pieceSvg(o === 'w' ? t.toUpperCase() : t).repeat(k) + '</span>';
    }
    const lead = material(c) - material(o);
    return html + (lead > 0 ? `<span class="adv">+${lead}</span>` : '');
  };
  const progress = () => {
    if (!S.busy) return '';
    if (!S.thinkMs) return '<div class="prog ind"><i></i></div>';
    const gone = Math.round(Math.min(performance.now() - S.thinkStart, S.thinkMs));
    return `<div class="prog"><i style="animation-duration:${S.thinkMs}ms;animation-delay:-${gone}ms"></i></div>`;
  };
  const bar = (c) => {
    if (c === S.color) {
      return `<div class="ava you ${c}">${pieceSvg(c === 'w' ? 'K' : 'k')}</div>` +
        `<div class="who"><b>You</b><small>${c === 'w' ? 'White' : 'Black'}</small></div><div class="caps">${taken(c)}</div>`;
    }
    const sub = (S.busy ? 'Thinking…' : strengthName() + (S.defensive ? ' · defensive' : ' · neutral'))
      .split(/(?= · )/).map((part) => `<span>${part}</span>`).join('');  // where space is short, the last parts go first
    return '<div class="ava eng"><svg viewBox="0 0 48 48" aria-hidden="true"><use href="#mark"/></svg></div>' +
      `<div class="who"><b>TekoEngine</b><small>${sub}</small></div><div class="caps">${taken(c)}</div>${progress()}`;
  };
  const top = S.flipped ? 'w' : 'b', bottom = S.flipped ? 'b' : 'w';
  const turn = S.ready && !over() && !reviewing() ? turnAfter(S.moves.length) : '';
  $('pTop').innerHTML = bar(top);
  $('pBottom').innerHTML = bar(bottom);
  $('pTop').classList.toggle('turn', turn === top);
  $('pBottom').classList.toggle('turn', turn === bottom);
}
export const fmtEval = (e) => (!e ? 'even' : e.mate ? `mate in ${Math.abs(e.mate)} for ${e.mate > 0 ? 'White' : 'Black'}`
  : Math.abs(e.cp) < 5 ? 'about even' : `${e.cp > 0 ? 'White' : 'Black'} +${(Math.abs(e.cp) / 100).toFixed(2)}`);

// The move list is updated in place: new moves fade in, a rating symbol
// pops in next to its move once (in a slot kept free for it, so the move
// doesn't shift), and the list scrolls smoothly to the newest move.
const moveEls = [];  // per ply: {b: button, n: move number or null, key, g}
let movesBuilt = false;
export function renderMoves() {
  const h = sanList(), n = shownN(), list = $('moves'), anim = movesBuilt && !motionOff.matches;
  list.classList.toggle('rated', S.liveRate || !!ratings());
  list.classList.toggle('none', !S.moves.length);
  while (moveEls.length > h.length) {
    const m = moveEls.pop();
    m.b.remove();
    if (m.n) m.n.remove();
  }
  for (let i = 0; i < h.length; i++) {
    let m = moveEls[i];
    if (!m) {
      m = { b: document.createElement('button'), n: null, key: '', g: '' };
      if (i % 2 === 0) m.n = list.appendChild(Object.assign(document.createElement('span'), { className: 'n', textContent: `${i / 2 + 1}.` }));
      m.b.dataset.ply = i + 1;
      m.b.innerHTML = '<span class="ris"></span><span class="san"></span>';
      list.appendChild(m.b);
      moveEls.push(m);
      if (anim) m.b.animate([{ opacity: 0, transform: 'translateY(4px)' }, { opacity: 1, transform: 'none' }], { duration: 260, easing: 'ease-out' });
    }
    const key = S.moves[i] + ' ' + h[i];
    if (m.key !== key) {
      m.b.lastChild.textContent = h[i];
      m.key = key;
      m.g = '';
      m.b.firstChild.textContent = '';
      m.b.removeAttribute('aria-label');
    }
    const r = rating(i + 1), g = r ? r.g : '', cls = 'mv' + (i + 1 === n ? ' cur' : '');
    if (m.b.className !== cls) m.b.className = cls;
    if (i + 1 === n) m.b.setAttribute('aria-current', 'true');
    else m.b.removeAttribute('aria-current');
    if (m.g !== g) {
      m.g = g;
      if (g) m.b.setAttribute('aria-label', `${h[i]}, ${RATINGS[g].name.toLowerCase()}`);
      else m.b.removeAttribute('aria-label');
      m.b.firstChild.innerHTML = g ? ratingIcon(g) : '';
      if (g && anim) m.b.firstChild.firstChild.animate(POP, { duration: 360, easing: POP_EASE });
    }
  }
  const smooth = anim ? 'smooth' : 'auto', cur = reviewing() && moveEls[n - 1] ? moveEls[n - 1].b : null;
  if (phone.matches) {  // a strip: keep the newest move, or the one shown, in view
    if (!reviewing()) {
      if (list.scrollWidth - list.scrollLeft - list.clientWidth > 2) list.scrollTo({ left: list.scrollWidth, behavior: smooth });
    } else if (cur && (cur.offsetLeft < list.scrollLeft || cur.offsetLeft + cur.offsetWidth > list.scrollLeft + list.clientWidth)) {
      list.scrollTo({ left: cur.offsetLeft - (list.clientWidth - cur.offsetWidth) / 2, behavior: smooth });
    }
  } else if (!reviewing()) {
    if (list.scrollHeight - list.scrollTop - list.clientHeight > 2) list.scrollTo({ top: list.scrollHeight, behavior: smooth });
  } else if (cur && (cur.offsetTop < list.scrollTop || cur.offsetTop + cur.offsetHeight > list.scrollTop + list.clientHeight)) {
    list.scrollTo({ top: cur.offsetTop - list.clientHeight / 2, behavior: smooth });
  }
  movesBuilt = true;
}

// The settings and buttons, as they are now.
export function renderControls() {
  for (const b of $('boards').children) b.setAttribute('aria-checked', b.dataset.boardOpt === S.board);
  for (const b of $('pieceStyles').children) b.setAttribute('aria-checked', b.dataset.piecesOpt === S.pieces);
  for (const b of $('pageThemes').children) b.setAttribute('aria-pressed', b.dataset.page === S.page);
  $('asWhite').setAttribute('aria-pressed', S.color === 'w');
  $('asBlack').setAttribute('aria-pressed', S.color === 'b');
  const sc = scaleOf(), v = strengthVal(), lv = $('levels');
  $('scaleCf').setAttribute('aria-pressed', S.scale === 'cf');
  $('scaleReal').setAttribute('aria-pressed', S.scale === 'real');
  if (lv.dataset.scale !== S.scale) {  // the presets of the chosen scale
    lv.innerHTML = sc.presets.map((p) =>
      `<button role="radio" aria-checked="false" data-level="${p.id}" data-elo="${p.elo}">${p.name}</button>`).join('');
    lv.dataset.scale = S.scale;
    lv.classList.toggle('six', sc.presets.length === 6);
  }
  for (const b of lv.children) b.setAttribute('aria-checked', +b.dataset.elo === v);
  Object.assign($('elo'), { min: sc.min, max: sc.full, step: sc.step });
  if (document.activeElement !== $('elo')) $('elo').value = v || sc.full;
  $('elo').setAttribute('aria-valuetext', strengthName());
  $('eloOut').textContent = !v ? 'Full' : S.scale === 'cf' ? `${v}` : `${v} Elo`;
  $('lvlDesc').textContent = strengthDesc();
  $('defensive').checked = S.defensive;
  $('liveRate').checked = S.liveRate;
  $('undo').disabled = !S.ready || !S.moves.length;
  $('hint').disabled = analysisMode() || !myTurn() || S.hinting;
  $('resign').disabled = !S.ready || !S.moves.length;
  $('resign').hidden = over();
  $('rematch').hidden = !over();  // New game takes Resign's place
  const n = shownN();
  $('navFirst').disabled = $('navPrev').disabled = n === 0;
  $('navNext').disabled = $('navLast').disabled = n === S.moves.length;
  $('copyPgn').disabled = !S.moves.length;
  $('sound').setAttribute('aria-pressed', S.sound);
  $('soundIco').innerHTML = S.sound ? SOUND_ON : SOUND_OFF;
}

// The bar shows TekoEngine's own (cautious) view during the game. Once the game
// is over it shows the neutral view of the position on the board, from the
// review or from the engine lines, and the result if the game ended there.
export function renderEval() {
  let e = S.evalWhite, end = '', turn = '';
  const rv = S.alt ? null : reviewDone();
  if (rv) {
    const p = rv.plies[shownN()];
    [e, end, turn] = [p.mate ? { mate: p.mate } : { cp: p.cp }, p.term, p.turn];
  } else if (S.alt || over()) {
    const a = linesCache.get(posKey()), atEnd = !S.alt && !reviewing();
    if (a) {
      const sg = a.turn === 'w' ? 1 : -1;
      [e, end, turn] = [a.mate ? { mate: sg * a.mate } : { cp: sg * a.score }, a.terminal, a.turn];
    } else if (!atEnd) return;  // keeps the last value until the engine lines are in
    else if (fresh() && S.st.status !== 'playing') [end, turn] = [S.st.status, S.st.turn];
  }
  let pct = 50, text = '';
  if (end === 'checkmate') { pct = turn === 'w' ? 0 : 100; text = `checkmate, ${turn === 'w' ? 'Black' : 'White'} wins`; }
  else if (end) text = 'drawn';
  else if (e) pct = e.mate ? (e.mate > 0 ? 100 : 0) : 100 / (1 + Math.exp(-e.cp / 300));
  $('evalfill').style.height = pct.toFixed(1) + '%';
  $('evalbar').setAttribute('aria-label', 'Evaluation: ' + (text || fmtEval(e)));
  // The score at the end of the side ahead: 1.3, M3, or the result
  const num = $('evalnum'), whiteAhead = pct >= 50, atBottom = whiteAhead !== S.flipped;
  num.textContent = text ? (pct === 50 ? '½' : pct > 50 ? '1-0' : '0-1') : !e ? '0.0' : e.mate ? `M${Math.abs(e.mate)}` : (Math.abs(e.cp) / 100).toFixed(1);
  num.style.top = atBottom ? 'auto' : '4px';
  num.style.bottom = atBottom ? '4px' : 'auto';
  num.style.color = whiteAhead ? '#24211f' : '#f4f1e6';
}
