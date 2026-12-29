// Talks to the engine, which runs in a worker (../engine/).
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

let worker = null, lastId = 0;
const pending = new Map();  // question id -> its promise's {resolve, reject}

// Asks the engine something: 'state', 'think', 'analyse', 'threat' or 'newGame'
// (see engine/engine-worker.js). It answers one question at a time, in order;
// questions asked while it starts wait until it is ready.
export const call = (cmd, args = {}) => new Promise((resolve, reject) => {
  const id = ++lastId;
  pending.set(id, { resolve, reject });
  worker.postMessage({ id, cmd, args });
});

// What the engine says about a position, named by its moves: the legal moves, the
// moves so far in SAN, check, how the game ended. Answers are kept, so going back
// or starting again needs no waiting.
const known = new Map();
export const knownState = (key) => known.get(key);
export async function askState(key) {
  const st = known.get(key) || await call('state', { moves: key });
  if (st.ok) known.set(key, st);
  if (known.size > 500) known.delete(known.keys().next().value);
  return st;
}

// Loads the engine; then either ready() or failed(why) is called.
export function startEngine({ ready, failed }) {
  worker = new Worker(new URL('../engine/engine-worker.js', import.meta.url));
  worker.onmessage = (e) => {
    const d = e.data;
    if (d.type === 'ready') { ready(); return; }
    if (d.type === 'error') { failed(`The engine could not start (${d.message}).`); return; }
    const p = pending.get(d.id);
    if (!p) return;
    pending.delete(d.id);
    if (d.error) p.reject(new Error(d.error));
    else p.resolve(d.result);
  };
  worker.onerror = () => failed('The engine could not start.');
}
