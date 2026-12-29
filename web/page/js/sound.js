// Sounds: short synthesised clicks and tones, no files.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

import { S } from './state.js';

let actx = null, noise = null;
export function unlockAudio() {
  if (!S.sound) return;
  try {
    if (!actx) actx = new (window.AudioContext || window.webkitAudioContext)();
    if (actx.state === 'suspended') actx.resume().catch(() => {});
  } catch (e) { actx = null; }
}
function knock(t, freq, gain) {
  if (!noise) {
    noise = actx.createBuffer(1, Math.floor(actx.sampleRate * 0.12), actx.sampleRate);
    const d = noise.getChannelData(0);
    for (let i = 0; i < d.length; i++) d[i] = Math.random() * 2 - 1;
  }
  const src = actx.createBufferSource();
  src.buffer = noise;
  const bp = actx.createBiquadFilter();
  bp.type = 'bandpass';
  bp.frequency.value = freq;
  bp.Q.value = 1.4;
  const g = actx.createGain();
  g.gain.setValueAtTime(gain, t);
  g.gain.exponentialRampToValueAtTime(0.001, t + 0.07);
  src.connect(bp);
  bp.connect(g);
  g.connect(actx.destination);
  src.start(t, 0, 0.08);
  const o = actx.createOscillator();
  o.frequency.setValueAtTime(freq / 9, t);
  o.frequency.exponentialRampToValueAtTime(freq / 16, t + 0.08);
  const og = actx.createGain();
  og.gain.setValueAtTime(gain * 0.9, t);
  og.gain.exponentialRampToValueAtTime(0.001, t + 0.1);
  o.connect(og);
  og.connect(actx.destination);
  o.start(t);
  o.stop(t + 0.11);
}
// A low, falling tone: a blunder.
function low(t) {
  const o = actx.createOscillator(), g = actx.createGain();
  o.type = 'triangle';
  o.frequency.setValueAtTime(220, t);
  o.frequency.exponentialRampToValueAtTime(123, t + 0.36);
  g.gain.setValueAtTime(0.0001, t);
  g.gain.exponentialRampToValueAtTime(0.3, t + 0.025);
  g.gain.exponentialRampToValueAtTime(0.0001, t + 0.42);
  o.connect(g);
  g.connect(actx.destination);
  o.start(t);
  o.stop(t + 0.45);
}
function chime(t, f, gain, len) {
  const o = actx.createOscillator();
  o.type = 'triangle';
  o.frequency.value = f;
  const g = actx.createGain();
  g.gain.setValueAtTime(0.0001, t);
  g.gain.exponentialRampToValueAtTime(gain, t + 0.015);
  g.gain.exponentialRampToValueAtTime(0.0001, t + len);
  o.connect(g);
  g.connect(actx.destination);
  o.start(t);
  o.stop(t + len + 0.02);
}
export function sound(kind) {
  if (!S.sound || !actx || actx.state !== 'running') return;
  try {
    const t = actx.currentTime + 0.005;
    if (kind === 'move') knock(t, 1700, 0.55);
    else if (kind === 'capture') { knock(t, 1300, 0.75); knock(t + 0.05, 2100, 0.4); }
    else if (kind === 'castle') { knock(t, 1700, 0.5); knock(t + 0.09, 1450, 0.45); }
    else if (kind === 'promote') { knock(t, 1700, 0.5); chime(t + 0.04, 784, 0.09, 0.25); chime(t + 0.12, 1175, 0.09, 0.35); }
    else if (kind === 'check') { knock(t, 1700, 0.55); chime(t + 0.03, 988, 0.12, 0.35); }
    else if (kind === 'premove') knock(t, 2600, 0.22);
    else if (kind === 'illegal') knock(t, 480, 0.6);
    else if (kind === 'end') [523.25, 659.25, 783.99].forEach((f, i) => chime(t + 0.15 + i * 0.13, f, 0.13, 0.6));
    else if (kind === 'brilliant') { knock(t, 1700, 0.5); [880, 1318.5, 1760].forEach((f, i) => chime(t + 0.06 + i * 0.08, f, 0.09, 0.4)); }
    else if (kind === 'shine') [880, 1318.5, 1760].forEach((f, i) => chime(t + i * 0.08, f, 0.08, 0.4));  // a brilliant move, rated
    else if (kind === 'great') [784, 1175].forEach((f, i) => chime(t + i * 0.09, f, 0.08, 0.35));
    else if (kind === 'blunder') low(t);
  } catch (e) {}
}
export const moveSound = (san) => sound(/[+#]/.test(san) ? 'check' : san.includes('=') ? 'promote' : san.includes('x') ? 'capture'
                                 : san.startsWith('O-O') ? 'castle' : 'move');
