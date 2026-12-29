// The game as PGN text, with the review's ratings and evaluations.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

import { GOOD, RATINGS } from './config.js';
import { S } from './state.js';
import { $, openModal, toast } from './ui.js';
import { result, sanList, strengthName, strengthVal } from './game.js';
import { rating, ratings, reviewDone } from './ratings.js';

function pgn() {
  const res = result(), tag = res ? res.tag : '*';
  const d = new Date(), two = (x) => String(x).padStart(2, '0');
  const engine = `TekoEngine (${strengthVal() ? strengthName().replace(' · ', ' ') : 'full strength'}, ${S.defensive ? 'defensive' : 'neutral'})`;
  const tags = [['Event', 'Casual game'], ['Site', 'TekoEngine in the browser'],
    ['Date', `${d.getFullYear()}.${two(d.getMonth() + 1)}.${two(d.getDate())}`],
    ['White', S.color === 'w' ? 'You' : engine], ['Black', S.color === 'b' ? 'You' : engine], ['Result', tag]];
  const words = [], rv = reviewDone(), rr = ratings();
  if (rr) tags.push(['Annotator', 'TekoEngine game review'], ...(rr.opening ? [['Opening', rr.opening]] : []));
  sanList().forEach((san, i) => {
    const r = rating(i + 1);
    if (i % 2 === 0) words.push(`${i / 2 + 1}.`);
    words.push(san + (r ? RATINGS[r.g].nag : ''));
    if (!r) return;
    const p = rv.plies[i + 1], prev = rv.plies[i];  // evaluation after the move, in pawns for White
    const ev = p.term === 'checkmate' ? '' : p.term === 'draw' ? '0.00' : p.mate ? `#${p.mate}` : (p.cp / 100).toFixed(2);
    let c = ev ? `[%eval ${ev}]` : '';
    if (!GOOD.includes(r.g)) c += ` ${RATINGS[r.g].name}. Best was ${prev.san}.`;
    else if (r.g === 'brilliant' || r.g === 'great') c += ` ${RATINGS[r.g].name} move.`;
    if (c.trim()) words.push(`{${c.trim()}}`);
  });
  words.push(tag);
  const lines = [];
  let line = '';
  for (const w of words) {
    if (line && line.length + 1 + w.length > 79) { lines.push(line); line = w; } else line = line ? line + ' ' + w : w;
  }
  lines.push(line);
  return tags.map(([k, v]) => `[${k} "${v}"]`).join('\n') + '\n\n' + lines.join('\n') + '\n';
}
export async function copyPgn() {
  const text = pgn();
  try {
    await navigator.clipboard.writeText(text);
    toast('Game copied as PGN');
  } catch (e) {
    $('pgnText').value = text;
    openModal($('pgnBox'));
    $('pgnText').focus();
    $('pgnText').select();
  }
}
