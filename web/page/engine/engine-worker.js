// Runs TekoEngine (WebAssembly, web/build.sh) off the page's main thread.
// Messages in:  {id, cmd: 'state' | 'think' | 'analyse' | 'threat' | 'newGame', args}
// Messages out: {type: 'ready', version} or {type: 'error', message} once, and
//               {id, result} or {id, error} for each question
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

// Both files of the engine download side by side
const wasm = fetch('teko.wasm').then((r) => (r.ok ? r.arrayBuffer() : Promise.reject(new Error(`teko.wasm: ${r.status}`))));
importScripts('teko.js');

let api = null;
const early = [];  // questions asked before the engine was ready

wasm.then((wasmBinary) => createTeko({ wasmBinary }))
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
    early.forEach(answer);
  })
  .catch((err) => postMessage({ type: 'error', message: String(err) }));

onmessage = (e) => { if (api) answer(e.data); else early.push(e.data); };

function answer({ id, cmd, args }) {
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
}
