// Fixed settings: the two strength scales, review depths, looks and colours.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

// Shared with the Node tools, so these are classic scripts (../shared/): the
// game review's rules, the human opening book and the opening names.
export const { TekoReview, TekoHumanBook, TEKO_OPENINGS: OPENINGS } = window;
export const { RATINGS, WEAK, GOOD, KEY_MOMENTS } = TekoReview;

export const FULL_MS = 3000;  // a move at full strength

// Strength, on one of two scales (S.scale), 0 meaning full strength on both:
//   real  "Real feel": an Elo on Stockfish's limited-strength scale, as
//         measured for the engine's strength limit (docs/RESULTS.md, section 7);
//   cf    "Chess.com feel": a rating meant to feel like an online player of
//         that rating, played with the human-like move choice; rating C
//         plays at Real-feel strength C - gap(C) (section 9).
// Each slider's top step is full strength.
export const SCALES = {
  real: { min: 400, full: 3000, step: 50, presets: [
    { id: 'beginner', name: 'Beginner', elo: 600 }, { id: 'casual', name: 'Casual', elo: 1000 },
    { id: 'club', name: 'Club', elo: 1600 }, { id: 'strong', name: 'Strong', elo: 2200 }, { id: 'full', name: 'Full', elo: 0 }] },
  cf: { min: 400, full: 2450, step: 50, presets: [
    { id: 'beginner', name: 'Beginner', elo: 400 }, { id: 'casual', name: 'Casual', elo: 800 },
    { id: 'club', name: 'Club', elo: 1200 }, { id: 'strong', name: 'Strong', elo: 1600 },
    { id: 'expert', name: 'Expert', elo: 2000 }, { id: 'full', name: 'Full', elo: 0 }] },
};
// Chess.com feel: how far below its Real-feel number a rating plays (250 up
// to 1200, narrowing to 100 at 2400; docs/RESULTS.md, section 9), and the
// human-like level whose measured Real-feel strength matches.
const cfGap = (c) => (c <= 1200 ? 250 : c >= 2400 ? 100 : 250 - ((c - 1200) * 150) / 1200);
const cfToReal = (c) => c - cfGap(c);
export const realToCf = (r) => (r <= 950 ? r + 250 : r >= 2300 ? r + 100 : ((r + 400) * 8) / 9);
// [level, measured Real-feel Elo], rising (docs/RESULTS.md, section 9)
const HUMAN_LEVELS = [[-25, -289], [0, -4], [5, 250], [10, 441], [20, 754], [30, 1049], [40, 1244],
  [50, 1535], [60, 1700], [70, 2061], [80, 2159], [90, 2541]];
export function humanLevel(c) {
  const t = cfToReal(c), L = HUMAN_LEVELS;
  if (t <= L[0][1]) return L[0][0];
  for (let i = 1; i < L.length; i++) {
    if (t <= L[i][1]) {
      const [l0, e0] = L[i - 1], [l1, e1] = L[i];
      return Math.round(l0 + ((t - e0) * (l1 - l0)) / (e1 - e0)) || 0;
    }
  }
  return L[L.length - 1][0];
}

// Review depths (nodes a position): a quick pass first, then the chosen depth
// sharpens it. secs: about how long a position takes on a laptop.
export const DEPTHS = { quick: { label: 'Quick', nodes: 250000, secs: 0.2 }, standard: { label: 'Standard', nodes: 1000000, secs: 0.6 },
                 deep: { label: 'Deep', nodes: 2500000, secs: 1.5 } };
export const DEPTH_ORDER = ['quick', 'standard', 'deep'];
export const THREAT_NODES = 100000;  // the opponent's threat before a weak move
export const LIVE_NODES = 150000;    // a position rated while you play

// Looks: board colours and piece styles (CSS: [data-board], [data-pieces])
export const BOARDS = [['green', 'Green'], ['brown', 'Brown'], ['blue', 'Blue'], ['grey', 'Grey'], ['purple', 'Purple']];
export const PIECE_STYLES = [['classic', 'Classic'], ['flat', 'Flat'], ['wood', 'Wood'], ['glass', 'Glass']];

// Right-click marks: plain, or with Shift, Ctrl (Cmd) or Alt for other colours
export const MARK = { none: 'rgba(235,97,80,.8)', shift: 'rgba(120,180,60,.85)', ctrl: 'rgba(60,150,220,.85)', alt: 'rgba(240,200,40,.85)' };
export const ARROW = { none: '#f39c2b', shift: '#6cae3a', ctrl: '#3a93d6', alt: '#e8c21f' };
export const HINT_ARROW = '#36a2e0';
export const BETTER_ARROW = '#5fc46e';  // the better move, in the game review
