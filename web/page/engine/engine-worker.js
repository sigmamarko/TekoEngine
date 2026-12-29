// Runs TekoEngine (WebAssembly, web/build.sh) off the page's main thread.
// Messages in:  {id, cmd: 'state' | 'think' | 'analyse' | 'threat' | 'newGame', args}
// Messages out: {type: 'ready', version} once, then {id, result} or {id, error}
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

importScripts('teko.js');

let api = null;

createTeko()
  .then((M) => {
    api = {
      init: M.cwrap('teko_init', 'string', []),
      newGame: M.cwrap('teko_new_game', null, []),
      state: M.cwrap('teko_state', 'string', ['string']),
      think: M.cwrap('teko_think', 'string', ['string', 'number', 'number', 'number', 'number', 'number']),
      analyse: M.cwrap('teko_analyse', 'string', ['string', 'number', 'number']),
      threat: M.cwrap('teko_threat', 'string', ['string', 'number']),
    };
    postMessage({ type: 'ready', version: api.init() });
  })
  .catch((err) => postMessage({ type: 'error', message: String(err) }));

onmessage = (e) => {
  const { id, cmd, args } = e.data;
  if (!api) {
    postMessage({ id, error: 'engine not ready' });
    return;
  }
  try {
    let result = null;
    if (cmd === 'newGame') api.newGame();
    else if (cmd === 'state') result = JSON.parse(api.state(args.moves));
    else if (cmd === 'think')
      result = JSON.parse(api.think(args.moves, args.movetime || 0, args.depth || 0, args.defensive ? 1 : 0, args.elo || 0,
                                    args.human === undefined || args.human === null ? -100 : args.human));
    else if (cmd === 'analyse') result = JSON.parse(api.analyse(args.moves, args.nodes || 200000, args.lines || 1));
    else if (cmd === 'threat') result = JSON.parse(api.threat(args.moves, args.nodes || 100000));
    postMessage({ id, result });
  } catch (err) {
    postMessage({ id, error: String(err) });
  }
};
