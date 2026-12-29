// TekoEngine's human opening book, for the page's "chess.com feel" strengths:
// common club openings, so the human-like levels open the way people do
// (1.e4 e5 2.Nf3 Nc6 3.Bc4, the Sicilian, the London...) instead of working
// every opening move out. Shared by the page and the Node tools
// (tools/human_feel.js, tools/game_rating.js).
//
// The book is a tree of moves in UCI notation, one per line, indented two
// spaces per ply, each with a weight: how often it is chosen among the moves
// at its branch (relative numbers, roughly how often club players pick them;
// a hand-made estimate). Positions are looked up by their board and side to
// move, so transpositions meet. A level plays from the book only in its first
// plies: 2 for the weakest, up to 14 for the strongest (depthFor).
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

(function (root, factory) {
  if (typeof module === 'object' && module.exports) module.exports = factory(require('./review-core.js'));
  else root.TekoHumanBook = factory(root.TekoReview);
})(this, function (R) {
  'use strict';
  const TREE = `
e2e4 55
  e7e5 45
    g1f3 70
      b8c6 75
        f1c4 42
          f8c5 50
            c2c3 35
              g8f6 70
                d2d4 70
                  e5d4 90
                    c3d4 80
                      c5b4 85
                        c1d2 55
                          b4d2 60
                            b1d2 100
                          f6e4 40
                        b1c3 45
                    e4e5 20
                      d7d5 60
                      f6e4 40
                d2d3 30
                  d7d6 60
                  a7a6 40
              d7d6 30
                d2d4 100
            e1g1 30
              g8f6 80
                d2d3 70
                  d7d6 70
                  e8g8 30
                d2d4 30
                  e5d4 100
              d7d6 20
                c2c3 100
            d2d3 25
              g8f6 75
                c2c3 50
                  d7d6 60
                  e8g8 40
                e1g1 50
                  d7d6 70
                  e8g8 30
              d7d6 25
                c2c3 100
            b2b4 10
              c5b4 80
                c2c3 100
                  b4a5 60
                  b4e7 40
              c5b6 20
          g8f6 40
            f3g5 40
              d7d5 85
                e4d5 100
                  c6a5 55
                    c4b5 100
                      c7c6 100
                        d5c6 100
                          b7c6 100
                  f6d5 45
                    d2d4 45
                    g5f7 55
                      e8f7 100
                        d1f3 100
                          f7e6 100
                            b1c3 100
              f8c5 15
            d2d3 35
              f8e7 40
                e1g1 100
              f8c5 60
                c2c3 50
                e1g1 50
            b1c3 15
              f6e4 40
              f8c5 60
            d2d4 10
              e5d4 100
                e1g1 60
                e4e5 40
          f8e7 5
          d7d6 5
        f1b5 25
          a7a6 60
            b5a4 75
              g8f6 85
                e1g1 100
                  f8e7 70
                    f1e1 100
                      b7b5 100
                        a4b3 100
                          d7d6 100
                            c2c3 100
                              e8g8 100
                  f6e4 30
                    d2d4 100
              d7d6 15
            b5c6 25
              d7c6 100
                e1g1 70
                  f7f6 100
                d2d4 30
          g8f6 30
            e1g1 60
              f6e4 100
                d2d4 100
                  e4d6 100
            d2d3 40
              f8c5 60
              d7d6 40
          d7d6 10
            d2d4 100
        d2d4 10
          e5d4 100
            f3d4 85
              g8f6 50
                d4c6 100
                  b7c6 100
                    e4e5 100
              f8c5 50
                c1e3 60
                  d8f6 100
                d4c6 40
            f1c4 15
        b1c3 15
          g8f6 85
            f1b5 40
              f8b4 50
              f8c5 50
            d2d4 30
              e5d4 100
                f3d4 100
            f1c4 30
              f6e4 40
              f8c5 60
          f8c5 15
        c2c3 5
          g8f6 60
          d7d5 40
      d7d6 12
        d2d4 70
          e5d4 60
            f3d4 100
              g8f6 100
                b1c3 100
                  f8e7 100
          g8f6 40
            b1c3 100
              b8d7 100
        f1c4 30
          f8e7 60
          c8g4 40
      g8f6 8
        f3e5 60
          d7d6 100
            e5f3 100
              f6e4 100
                d2d4 100
                  d6d5 100
        b1c3 40
          b8c6 100
      f7f6 2
      d8e7 3
    f1c4 10
      g8f6 60
        d2d3 70
          c7c6 40
          f8c5 60
        b1c3 30
      f8c5 40
        d1h5 30
          d8e7 100
        g1f3 70
    b1c3 8
      g8f6 60
        f2f4 40
          d7d5 100
        f1c4 40
          f6e4 50
          b8c6 50
        g1f3 20
      b8c6 40
        f1c4 60
        g1f3 40
    d2d4 5
      e5d4 100
        d1d4 70
          b8c6 100
            d4e3 100
        g1f3 30
    d1h5 4
      b8c6 100
        f1c4 100
          g7g6 60
            h5f3 100
              g8f6 100
          d8e7 40
    f2f4 3
      e5f4 100
        g1f3 100
          g7g5 50
          d7d5 50
  c7c5 15
    g1f3 65
      d7d6 45
        d2d4 85
          c5d4 100
            f3d4 100
              g8f6 100
                b1c3 100
                  a7a6 45
                  g7g6 30
                  b8c6 25
        f1b5 15
      b8c6 35
        d2d4 70
          c5d4 100
            f3d4 100
              g8f6 60
                b1c3 100
                  e7e5 50
                  d7d6 50
              g7g6 40
        f1b5 30
          g7g6 100
      e7e6 20
        d2d4 100
          c5d4 100
            f3d4 100
              a7a6 50
              b8c6 50
    b1c3 15
      b8c6 100
        g2g3 60
          g7g6 100
            f1g2 100
              f8g7 100
        f2f4 40
    c2c3 12
      g8f6 60
        e4e5 100
          f6d5 100
            d2d4 100
              c5d4 100
      d7d5 40
        e4d5 100
          d8d5 100
    f1c4 5
      e7e6 100
    d2d4 3
      c5d4 100
        c2c3 100
  e7e6 8
    d2d4 90
      d7d5 100
        e4e5 35
          c7c5 100
            c2c3 100
              b8c6 100
                g1f3 100
                  d8b6 100
        b1c3 40
          g8f6 55
            c1g5 50
            e4e5 50
              f6d7 100
          f8b4 45
            e4e5 100
              c7c5 100
        e4d5 15
          e6d5 100
            g1f3 100
        b1d2 10
          g8f6 50
          c7c5 50
    g1f3 10
      d7d5 100
  c7c6 8
    d2d4 80
      d7d5 100
        e4e5 35
          c8f5 100
            g1f3 100
              e7e6 100
        b1c3 40
          d5e4 100
            c3e4 100
              c8f5 100
                e4g3 100
                  f5g6 100
        e4d5 25
          c6d5 100
            f1d3 100
              b8c6 100
    b1c3 20
      d7d5 100
        g1f3 100
  d7d5 8
    e4d5 100
      d8d5 70
        b1c3 100
          d5a5 60
            d2d4 100
              g8f6 100
                g1f3 100
          d5d8 20
          d5d6 20
      g8f6 30
        d2d4 100
          f6d5 100
  b8c6 4
    g1f3 60
      e7e5 100
    d2d4 40
      d7d5 100
  d7d6 4
    d2d4 100
      g8f6 100
        b1c3 100
          g7g6 100
  g7g6 3
    d2d4 100
      f8g7 100
        b1c3 100
          d7d6 100
  g8f6 3
    e4e5 100
      f6d5 100
        d2d4 100
          d7d6 100
d2d4 30
  d7d5 50
    c2c4 45
      e7e6 45
        b1c3 70
          g8f6 100
            c1g5 60
              f8e7 100
                e2e3 100
                  e8g8 100
                    g1f3 100
            g1f3 40
              f8e7 100
        g1f3 30
          g8f6 100
      c7c6 30
        g1f3 60
          g8f6 100
            b1c3 100
              d5c4 50
              e7e6 50
        b1c3 40
          g8f6 100
      d5c4 20
        e2e3 50
          g8f6 100
        g1f3 30
          g8f6 100
            e2e3 100
              e7e6 100
        e2e4 20
          e7e5 100
      e7e5 5
        d4e5 100
          d5d4 100
    c1f4 22
      g8f6 50
        e2e3 100
          e7e6 50
            g1f3 100
          c7c5 30
            c2c3 100
          c8f5 20
      c7c5 30
        e2e3 100
          b8c6 100
            c2c3 100
      c8f5 20
        e2e3 100
          e7e6 100
    g1f3 15
      g8f6 100
        c2c4 40
        c1f4 40
        e2e3 20
          e7e6 100
            f1d3 100
              c7c5 100
                c2c3 100
    e2e3 12
      g8f6 100
        f1d3 50
        g1f3 50
    b1c3 6
      g8f6 100
        c1g5 100
  g8f6 35
    c2c4 55
      e7e6 50
        b1c3 55
          f8b4 100
            e2e3 50
            d1c2 50
        g1f3 45
          d7d5 50
          b7b6 50
      g7g6 40
        b1c3 100
          f8g7 65
            e2e4 100
              d7d6 100
                g1f3 100
                  e8g8 100
          d7d5 35
            c4d5 100
              f6d5 100
                e2e4 100
                  d5c3 100
                    b2c3 100
      c7c5 10
        d4d5 100
          e7e6 50
          b7b5 50
    c1f4 25
      d7d5 50
        e2e3 100
      g7g6 25
        e2e3 100
      e7e6 25
        e2e3 100
    g1f3 20
      d7d5 40
        c2c4 50
        c1f4 50
      g7g6 30
        c2c4 50
        g2g3 50
      e7e6 30
        c2c4 100
  e7e6 5
    c2c4 50
      g8f6 100
    e2e4 30
      d7d5 100
    g1f3 20
  f7f5 4
    g2g3 50
      g8f6 100
        f1g2 100
          e7e6 100
    c2c4 30
      g8f6 100
        b1c3 100
    c1f4 20
  c7c5 3
    d4d5 100
      g8f6 60
      e7e5 40
  g7g6 3
    e2e4 60
      f8g7 100
    c2c4 40
  d7d6 2
    e2e4 100
      g8f6 100
        b1c3 100
g1f3 5
  d7d5 40
    d2d4 50
      g8f6 100
    g2g3 50
      g8f6 100
        f1g2 100
  g8f6 40
    c2c4 50
    g2g3 50
  c7c5 20
    c2c4 100
c2c4 5
  e7e5 40
    b1c3 100
      g8f6 100
        g1f3 50
          b8c6 100
        g2g3 50
  g8f6 35
    b1c3 100
      e7e6 50
      g7g6 50
  c7c5 25
    b1c3 100
      b8c6 100
        g2g3 100
e2e3 2
  e7e5 50
    d2d4 100
  d7d5 50
    d2d4 100
g2g3 1
  d7d5 100
    f1g2 100
b2b3 1
  e7e5 100
    c1b2 100
      b8c6 100
f2f4 1
  d7d5 100
    g1f3 100
      g8f6 100
`;

  // position key -> Map(move -> weight)
  const table = new Map();
  const keyOf = (board, turn) => R.positionHash(board, turn);
  (function build() {
    const path = [];   // moves on the way to the current line
    const boards = []; // board before each move of the path
    for (const raw of TREE.split('\n')) {
      if (!raw.trim()) continue;
      const depth = (raw.length - raw.trimStart().length) / 2;
      const [move, w] = raw.trim().split(/\s+/);
      path.length = depth;
      boards.length = depth + 1;
      if (!boards[0]) boards[0] = R.replay([])[0];
      const board = boards[depth], turn = depth % 2 ? 'b' : 'w', key = keyOf(board, turn);
      if (!table.has(key)) table.set(key, new Map());
      const opts = table.get(key);
      opts.set(move, (opts.get(move) || 0) + Number(w));
      path.push(move);
      boards[depth + 1] = R.applyMove(board, move);
    }
  })();

  // How many plies a human-like level (-50 to 100) plays from the book.
  const depthFor = (level) => Math.max(2, Math.min(14, Math.round(3 + level / 8)));

  // The book moves stored for the position after `moves` (UCI), as [move, weight].
  function moves(list) {
    const boards = R.replay(list), key = keyOf(boards[boards.length - 1], list.length % 2 ? 'b' : 'w');
    return table.has(key) ? [...table.get(key)] : [];
  }

  // A book move for the position after `list` at this level, chosen at random
  // by weight (rand() in [0, 1)), or null when out of book or past the level's
  // depth.
  function pick(list, level, rand = Math.random) {
    if (list.length >= depthFor(level)) return null;
    const opts = moves(list);
    if (!opts.length) return null;
    let x = rand() * opts.reduce((s, [, w]) => s + w, 0);
    for (const [m, w] of opts) {
      x -= w;
      if (x < 0) return m;
    }
    return opts[opts.length - 1][0];
  }

  // Every line of the tree, from the start, as UCI move lists (for tests).
  function lines() {
    const out = [], path = [];
    const rows = TREE.split('\n').filter((r) => r.trim());
    rows.forEach((raw, i) => {
      const depth = (raw.length - raw.trimStart().length) / 2;
      path.length = depth;
      path.push(raw.trim().split(/\s+/)[0]);
      const next = rows[i + 1], nextDepth = next ? (next.length - next.trimStart().length) / 2 : -1;
      if (nextDepth <= depth) out.push(path.slice());
    });
    return out;
  }

  return { pick, moves, depthFor, lines, size: () => table.size };
});
