// Starts the page: draws the saved game, then loads the engine.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

import { S } from './state.js';
import { startEngine } from './engine.js';
import { renderStatus } from './status.js';
import { renderAll } from './render.js';
import { ensurePos } from './explore.js';
import { liveQueue, restoreReview, startReview } from './review.js';
import { engineMove, refresh } from './play.js';
import { initInput } from './input.js';
import { initControls } from './controls.js';

restoreReview();
initInput();
initControls();
renderAll();
startEngine({
  ready() {
    S.ready = true;
    refresh().then(() => {
      engineMove();
      if (S.reviewWanted) { S.reviewWanted = false; startReview(); }
      ensurePos();
      liveQueue();
    });
  },
  failed(why) {
    S.failed = why;
    renderStatus();
  },
});
