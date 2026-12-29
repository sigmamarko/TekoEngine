// The status card: what is happening, and what the engine thinks of the move or
// position shown.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

import { GOOD, RATINGS, TekoReview } from './config.js';
import { turnAfter } from './chess.js';
import { S } from './state.js';
import { $, esc, ICONS, put, ratingIcon, sink } from './ui.js';
import {
  closeKey, fresh, linesCache, moveLabel, posKey, posMoves, result, reviewing, sanList, shownN
} from './game.js';
import { rating, ratings, reviewDone, sideOf } from './ratings.js';
import { applyCoach, coachNote } from './coach.js';
import { fmtEval } from './panels.js';

const fmtNodes = (n) => (n >= 1e6 ? (n / 1e6).toFixed(1) + 'M' : Math.max(1, Math.round(n / 1000)) + 'k');
export function renderStatus() {
  if (S.ready && !S.failed && !fresh()) return;  // it changes once the engine has answered about this position
  const status = sink(), info = sink(), pv = sink();
  const note = statusBody(status, info, pv);
  put($('status'), status);
  put($('info'), info);
  put($('pv'), pv);
  applyCoach(note || null);
}
// Fills in the texts; returns the coach's note, if there is one.
function statusBody(status, info, pv) {
  const res = result();
  $('result').hidden = !res || S.closed === closeKey() || reviewing() || !!reviewDone();
  if (res) {
    $('resultTitle').textContent = res.title;
    $('resultText').textContent = res.text;
    $('resIcon').innerHTML = ICONS[res.kind];
  }
  $('live').hidden = S.alt ? S.alt.mode !== 'explore' : !reviewing() || !!res;
  $('panel').classList.toggle('steady', !!res);
  renderAltActs();
  renderLines(res);
  if (S.failed) { status.textContent = S.failed; info.textContent = 'Reload the page to try again.'; return; }
  const wait = () => {
    status.innerHTML = '<span class="late">Starting the engine…</span>';
    info.innerHTML = '<span class="prog ind late"><i></i></span>';
  };
  if (!S.ready && !fresh()) { wait(); return; }
  if (S.alt && S.alt.mode === 'retry') { explainRetry(status, info); return; }
  if (S.alt) { explainExplore(status, info, pv); return; }
  if (reviewDone()) { explainMove(status, info, pv); return; }
  if (reviewing()) {
    status.textContent = S.view ? `Move ${moveLabel(S.view)}` : 'Start position';
    info.textContent = res ? 'An earlier position of the game: move a piece to explore from here.'
      : 'You are looking at an earlier position. Click the board to go back to the game.';
    return;
  }
  if (res) { status.textContent = res.title; info.textContent = res.text; return; }
  if (!S.ready) { wait(); return S.liveRate && S.moves.length ? coachNote() : null; }
  if (S.busy) status.innerHTML = 'Thinking<span class="dots"><span>.</span><span>.</span><span>.</span></span>';
  else if (turnAfter(S.moves.length) === S.color) status.textContent = fresh() && S.st.check ? 'Check! Your move' : 'Your move';
  else status.textContent = 'TekoEngine to move';

  const hint = S.hint && S.hint.key === S.moves.join(' ') ? S.hint : null, last = S.moves.length;
  if (S.hinting) info.textContent = 'Looking for a good move for you…';
  else if (hint) info.textContent = `Hint: ${hint.san}${hint.book ? ', a book move' : ''}`;
  else if (S.info && S.info.ok) {
    const r = S.info;
    info.textContent = r.book ? `TekoEngine played ${r.san} from its opening book`
      : `TekoEngine played ${r.san} · depth ${r.depth} · ${fmtNodes(r.nodes)} positions` + (S.evalWhite ? ` · ${fmtEval(S.evalWhite)}` : '');
    if (!r.book && r.pv.length > 1 && !S.liveRate) pv.textContent = 'Expected line: ' + r.pv.join(' ');
  } else if (!last) info.textContent = S.color === 'w' ? 'You have White and move first.' : '';
  else if (sideOf(last) !== S.color) info.textContent = `TekoEngine played ${sanList()[last - 1] || ''}`;
  return S.liveRate && last ? coachNote() : null;
}

// A line of moves in SAN with move numbers; `plies` moves were made before it.
function lineText(sans, plies) {
  const out = [];
  sans.forEach((san, i) => {
    const p = plies + i;
    if (p % 2 === 0) out.push(`${p / 2 + 1}.`);
    else if (i === 0) out.push(`${(p + 1) / 2}…`);
    out.push(san);
  });
  return out.join(' ').replace(/(\d+\.|…) /g, '$1 ');
}
const pct = (v) => Math.round(v) + '%';

// The status card explains the shown move once the game is reviewed.
function explainMove(status, info, pv) {
  const rv = reviewDone(), r = ratings(), n = shownN();
  if (!r) return;
  if (!n) {
    status.textContent = 'Start position';
    info.textContent = (r.opening ? `Opening: ${r.opening}. ` : '') + 'Step through the moves to see how each one was rated, or move a piece to explore.';
    return;
  }
  const x = r.grades[n], prev = rv.plies[n - 1], here = rv.plies[n], G = RATINGS[x.g];
  const whose = sideOf(n) === S.color ? 'Your' : "TekoEngine's";
  status.innerHTML = ratingIcon(x.g) + esc(`${moveLabel(n)} is ${G.word}`);
  let text = TekoReview.reason(n, r, rv.plies, S.moves);
  if (!here.term) {
    text += GOOD.includes(x.g) ? ` ${whose} winning chances: ${pct(x.after)}.`
      : ` ${TekoReview.bestNote(n, r, rv.plies, S.moves)} ${whose} winning chances went from ${pct(x.before)} to ${pct(x.after)}.`;
  }
  info.textContent = text;
  const lines = [];
  if (!GOOD.includes(x.g) && prev.pv && prev.pv.length) lines.push('Best line: ' + lineText(prev.pv.slice(0, 7), n - 1));
  if (!here.term && here.pv && here.pv.length) lines.push(`After ${moveLabel(n)}: ` + lineText(here.pv.slice(0, 7), n));
  pv.textContent = lines.join('\n');
}
const fmtLine = (s, l) => (l.mate ? `${s * l.mate > 0 ? '' : '−'}#${Math.abs(l.mate)}`
  : `${s * l.score >= 0 ? '+' : '−'}${(Math.abs(l.score) / 100).toFixed(2)}`);
// The engine's best lines, once the game is over (explore.js works them out).
function renderLines(res) {
  const el = $('elines'), on = (!!S.alt || !!res) && !(S.alt && S.alt.mode === 'retry') && !S.failed;
  el.hidden = !on;
  if (!on) { put(el, sink()); return; }
  const a = linesCache.get(posKey());
  let html = '<h3 class="grh">Engine lines <small>· move a piece to explore</small></h3><div class="erows">';
  if (!a) html += `<p class="grnote">${S.ready ? 'Thinking…' : 'Starting the engine…'}</p>`;
  else if (a.terminal) html += `<p class="grnote">${a.terminal === 'checkmate' ? 'Checkmate' : 'Stalemate'}: no moves left.</p>`;
  else {
    const sg = a.turn === 'w' ? 1 : -1, plies = posMoves().length;
    html += a.lines.map((l) => `<div class="eline"><b>${fmtLine(sg, l)}</b><span>${esc(lineText(l.pv.slice(0, 7), plies))}</span></div>`).join('');
  }
  put(el, { innerHTML: html + '</div>' });
}
function explainExplore(status, info, pv) {
  const base = S.alt.base, line = S.alt.sans;
  status.textContent = S.alt.auto ? 'Best line' : 'Exploring';
  info.textContent = line.length ? (S.alt.auto ? 'Best line: ' : 'Your line: ') + lineText(line, base)
    : S.alt.auto ? 'Playing the best line…' : 'Move a piece to explore.';
  pv.textContent = base ? `From the game after ${moveLabel(base)}.` : 'From the start position.';
}
function explainRetry(status, info) {
  const R = S.retry, k = R.list[R.idx], x = rating(k);
  if (R.state === 'done') {
    status.textContent = 'Retry finished';
    info.textContent = `You found a better move ${R.solved} time${R.solved === 1 ? '' : 's'} out of ${R.list.length}.`;
    return;
  }
  status.textContent = `Retry ${R.idx + 1} of ${R.list.length}`;
  info.textContent = R.msg || `In the game you played ${moveLabel(k)}, ${RATINGS[x.g].word}. Find a better move.`;
}
function renderAltActs() {
  const el = $('altActs'), R = S.retry;
  if (!(S.alt && S.alt.mode === 'retry' && R)) {
    const rv = reviewDone(), n = shownN(), prev = rv && !S.alt && n > 0 ? rv.plies[n - 1] : null, r = prev ? ratings() : null;
    const x = r && r.grades[n];
    if (prev && x && !GOOD.includes(x.g) && prev.pvUci && prev.pvUci.length) {
      put(el, { textContent: '', innerHTML: '<button data-act="bestline"><svg class="ico" viewBox="0 0 24 24" aria-hidden="true"><path d="M8 5v14l11-7z"/></svg>Show best line</button>' });
      el.hidden = false;
    } else { el.hidden = true; put(el, { textContent: '', innerHTML: '' }); }
    return;
  }
  el.htmlKey = undefined;
  const b = (act, label, primary) => `<button class="${primary ? 'primary' : ''}" data-act="${act}">${label}</button>`;
  const last = R.idx + 1 >= R.list.length;
  let html = '';
  if (R.state === 'ask') html = b('solution', 'Show solution') + b('skip', last ? 'Finish' : 'Skip');
  else if (R.state !== 'done') html = b('next', last ? 'Finish' : 'Next mistake', true);
  html += b('exit', R.state === 'done' ? 'Back to the review' : 'Stop');
  el.innerHTML = html;
  el.hidden = false;
}
