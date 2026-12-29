// The game review card: accuracy, graph, phases, ratings and your mistakes.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

import { DEPTH_ORDER, DEPTHS, RATINGS, realToCf, TekoReview, WEAK } from './config.js';
import { S } from './state.js';
import { $, esc, put, ratingIcon } from './ui.js';
import { moveLabel, result, shownN } from './game.js';
import { keyMoments, myMistakes, ratings, reviewFor, sideOf } from './ratings.js';

// White's winning chances over the game (light area from the bottom), with
// the key moves as dots and a line at the shown position.
function graphSvg(r) {
  const n = r.w.length - 1, W = Math.max(1, n), y = (v) => (100 - v).toFixed(2);
  let dots = '';
  for (let k = 1; k <= n; k++) {
    const g = r.grades[k].g;
    const dy = Math.max(6, Math.min(94, 100 - r.w[k])).toFixed(2);  // keep the dot inside the graph
    if (WEAK.includes(g) || g === 'brilliant' || g === 'great') dots += `<line class="dot q-${g}" x1="${k}" y1="${dy}" x2="${k}" y2="${dy}"/>`;
  }
  return `<svg class="grgraph" id="grGraph" viewBox="0 0 ${W} 100" preserveAspectRatio="none" role="img" ` +
    'aria-label="Graph of White\'s winning chances during the game. Click it to go to a move.">' +
    `<polygon class="area" points="0,100 ${r.w.map((v, k) => `${k},${y(v)}`).join(' ')} ${W},100"/>` +
    `<line class="mid" x1="0" y1="50" x2="${W}" y2="50"/><line class="now" x1="0" y1="0" x2="0" y2="100"/>${dots}</svg>`;
}

export function renderReview() {
  const res = result(), rv = reviewFor(), card = $('gr'), body = $('grBody');
  card.hidden = !S.ready || !res;
  $('grStop').hidden = card.hidden || !rv || rv.done;
  if (card.hidden) return;
  const focused = body.contains(document.activeElement) ? document.activeElement.id || document.activeElement.dataset.ply : undefined;
  const total = S.moves.length;
  const view = (html) => { if (body.htmlKey !== html) { body.innerHTML = html; body.htmlKey = html; return true; } return false; };
  const bar = (sel, k, n) => {
    const el = body.querySelector(sel);
    el.setAttribute('aria-valuenow', k);
    el.firstChild.style.transform = `scaleX(${(k / Math.max(1, n)).toFixed(3)})`;
  };
  if (!rv) {
    const est = (d) => {
      const secs = (S.moves.length + 1) * (DEPTHS.quick.secs + (d === 'quick' ? 0 : DEPTHS[d].secs));
      return secs < 60 ? `about ${Math.max(5, Math.round(secs / 5) * 5)} s` : `about ${Math.round(secs / 60)} min`;
    };
    view('<p class="grnote">TekoEngine goes over every move of the game, rates it and shows what would have been better.</p>' +
      '<span class="label" id="depthLabel">Depth</span><div class="seg three depths" id="grDepth" role="group" aria-labelledby="depthLabel">' +
      DEPTH_ORDER.map((d) => `<button data-depth="${d}" aria-pressed="${S.reviewDepth === d}">${DEPTHS[d].label}<small>${est(d)}</small></button>`).join('') +
      '</div><p class="grnote grdepth">A quick pass comes first; a deeper setting then sharpens every rating.</p>' +
      '<button class="primary wide" id="grStart">Review game</button>');
    return;
  }
  if (!rv.done) {
    const k = Math.min(rv.plies.length, total);
    view(`<div class="grprog" id="grProg" role="progressbar" aria-label="Review progress" aria-valuemin="0" aria-valuemax="${total}"><i></i></div>` +
      '<p class="grnote" id="grProgText"></p>');
    bar('#grProg', k, total);
    put($('grProgText'), { textContent: `Reviewing move ${Math.min(k + 1, total)} of ${total}…`, innerHTML: null });
    return;
  }
  const r = ratings();
  if (!r) return;
  const you = S.color, eng = you === 'w' ? 'b' : 'w', fmt = (x) => (x === null ? '–' : x.toFixed(1));
  const count = { w: {}, b: {} }, made = { w: 0, b: 0 };
  for (let k = 1; k <= total; k++) {
    const c = count[sideOf(k)], g = r.grades[k].g;
    c[g] = (c[g] || 0) + 1;
    made[sideOf(k)]++;
  }
  // The estimated game rating needs a few moves to mean anything
  const rate = (side) => {
    if (made[side] < 8 || r.acc[side] === null) return 'Game rating –';
    const real = TekoReview.gameRating(r.acc[side], rv.depth || 'quick');
    return S.scale === 'cf' ? `Game rating ~${Math.round(realToCf(real) / 50) * 50} (chess.com feel)` : `Game rating ~${real} (real feel)`;
  };
  const moments = keyMoments(), n = shownN();
  const prevK = [...moments].reverse().find((k) => k < n), nextK = moments.find((k) => k > n);
  const deeper = !rv.sharp && DEPTH_ORDER.indexOf(S.reviewDepth) > DEPTH_ORDER.indexOf(rv.depth || 'quick');
  let html = `<p class="grnote">${esc(res.title)}${/[!.]$/.test(res.title) ? '' : '.'} ${esc(res.text)}` +
    (r.opening ? `<br>Opening: ${esc(r.opening)}` : '') + '</p>' +
    (deeper ? `<button class="small grdeeper" id="grDeeper">Sharpen with a ${DEPTHS[S.reviewDepth].label.toLowerCase()} review</button>` : '') +
    '<h3 class="grh">Accuracy</h3>' +
    `<div class="gracc"><div><b id="accYou">${fmt(r.acc[you])}</b><small>You</small><span class="grr" id="rateYou">${rate(you)}</span></div>` +
    `<div><b id="accEngine">${fmt(r.acc[eng])}</b><small>TekoEngine</small><span class="grr" id="rateEngine">${rate(eng)}</span></div></div>` +
    graphSvg(r) +
    '<div class="grnav"><button id="grPrev">‹ Key moment</button><button id="grNext">Key moment ›</button></div>';
  const pill = (a) => {
    const g = TekoReview.phaseRating(a);
    return g ? `<span class="pill q-${g}" title="${RATINGS[g].name}">${a.toFixed(0)}</span>` : '<span class="pill none">–</span>';
  };
  html += '<h3 class="grh">Game phases</h3><div class="grphases" id="grPhases"><span></span><span class="h">You</span><span class="h">Engine</span>';
  ['Opening', 'Middlegame', 'Endgame'].forEach((name, i) => { html += `<span>${name}</span>${pill(r.phases[you][i])}${pill(r.phases[eng][i])}`; });
  html += '</div><h3 class="grh">Move ratings</h3><div class="grcounts"><span></span><span class="h">You</span><span class="h">Engine</span>';
  for (const id of Object.keys(RATINGS)) {
    const a = count[you][id] || 0, b = count[eng][id] || 0;
    if (id === 'forced' && !a && !b) continue;
    html += `<span class="k">${ratingIcon(id)}${RATINGS[id].name}</span>` +
      `<span class="v">${a}</span><span class="v">${b}</span>`;
  }
  html += '</div>';
  const weak = myMistakes();
  html += '<h3 class="grh">Your mistakes</h3>' + (weak.length
    ? '<div class="grmoments">' + weak.map((k) => `<button data-ply="${k}" ` +
        `aria-label="${esc(moveLabel(k))}, ${RATINGS[r.grades[k].g].name.toLowerCase()}">${ratingIcon(r.grades[k].g)}${esc(moveLabel(k))}</button>`).join('') +
      `</div><button class="primary wide grretry" id="grRetry">Retry your mistakes</button>`
    : '<p class="grnote">None: every move you played held up.</p>');
  // The sharpening line stays put above the rest, which is rebuilt only when it changes
  if (!body.querySelector('#grMain')) {
    body.innerHTML = '<div class="grsharp" id="grSharp" hidden><p class="grnote" id="grSharpText"></p>' +
      '<div class="grprog" id="grSharpBar" role="progressbar" aria-label="Sharpening progress" aria-valuemin="0"><i></i></div></div><div id="grMain"></div>';
    body.htmlKey = null;
  }
  const main = $('grMain');
  if (main.htmlKey !== html) {
    main.innerHTML = html;
    main.htmlKey = html;
    const again = focused !== undefined && (body.querySelector(`#${focused}`) || body.querySelector(`[data-ply="${focused}"]`));
    if (again) again.focus({ preventScroll: true });
  }
  // What changes from step to step, updated in place
  const now = body.querySelector('#grGraph .now');
  if (now) { now.setAttribute('x1', n); now.setAttribute('x2', n); }
  $('grPrev').disabled = prevK === undefined;
  $('grNext').disabled = nextK === undefined;
  const sharp = $('grSharp');
  sharp.hidden = !rv.sharp;
  if (rv.sharp) {
    put($('grSharpText'), { textContent: `Sharpening with a ${DEPTHS[rv.sharp.depth].label.toLowerCase()} review: move ${Math.min(rv.sharp.k + 1, rv.sharp.total)} of ${rv.sharp.total}…`, innerHTML: null });
    $('grSharpBar').setAttribute('aria-valuemax', rv.sharp.total);
    bar('#grSharpBar', rv.sharp.k, rv.sharp.total);
  }
}
