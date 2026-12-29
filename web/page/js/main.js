// Starts the page: draws the saved game, shows the page, then loads the engine.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

import { S } from './state.js';
import { askState, startEngine } from './engine.js';
import { renderStatus } from './status.js';
import { renderAll } from './render.js';
import { ensurePos } from './explore.js';
import { restoreLive } from './ratings.js';
import { liveQueue, restoreReview } from './review.js';
import { engineMove, refresh } from './play.js';
import { initInput } from './input.js';
import { initControls } from './controls.js';

restoreReview();
restoreLive();
initInput();
initControls();
renderAll();
void document.body.offsetWidth;  // settles the saved game in place, without animations
document.documentElement.classList.remove('loading');
startEngine({
  ready() {
    S.ready = true;
    refresh().then(() => {
      engineMove();
      ensurePos();
      liveQueue();
    });
    askState('');  // the start position, so that New game never has to wait
  },
  failed(why) {
    S.failed = why;
    renderStatus();
  },
});
