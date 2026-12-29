// Draws the whole page.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

import { renderBoard } from './board.js';
import { renderControls, renderEval, renderMoves, renderPlayers } from './panels.js';
import { renderStatus } from './status.js';
import { renderReview } from './review-card.js';

// Draws everything as S says; each part changes only what differs.
export function renderAll() {
  renderBoard();
  renderPlayers();
  renderStatus();
  renderMoves();
  renderControls();
  renderEval();
  renderReview();
}
