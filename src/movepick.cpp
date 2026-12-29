// TekoEngine - movepick.cpp
//
// Copyright (C) 2026 sigmamarko
// Parts based on Stockfish, Copyright (C) 2004-2021 The Stockfish developers
// (see THIRD_PARTY.md)
// SPDX-License-Identifier: GPL-3.0-or-later

#include "movepick.h"

#include <algorithm>

namespace teko {

namespace {

enum Stage {
    MAIN_TT, CAPTURE_INIT, GOOD_CAPTURE, REFUTATION, QUIET_INIT, QUIET, BAD_CAPTURE,
    EVASION_TT, EVASION_INIT, EVASION,
    QS_TT, QCAPTURE_INIT, QCAPTURE, QCHECK_INIT, QCHECK
};

// Sorts moves in descending order up to and including a given limit. The
// order of moves smaller than the limit is left unspecified.
void partial_insertion_sort(ExtMove* begin, ExtMove* end, int limit) {
    for (ExtMove *sortedEnd = begin, *p = begin + 1; p < end; ++p)
        if (p->value >= limit) {
            ExtMove tmp = *p, *q;
            *p = *++sortedEnd;
            for (q = sortedEnd; q != begin && (q - 1)->value < tmp.value; --q) *q = *(q - 1);
            *q = tmp;
        }
}

}  // namespace

MovePicker::MovePicker(const Position& p, Move ttm, int d, const ButterflyHistory* mh, const CaptureHistory* ch,
                       const PieceToHistory** contHist, const Move* killers, Move counterMove)
    : pos(p), mainHistory(mh), captureHistory(ch), continuationHistory(contHist), ttMove(ttm),
      refutations{killers[0], killers[1], counterMove}, depth(d) {
    stage = (pos.checkers() ? EVASION_TT : MAIN_TT) + !(ttm && pos.pseudo_legal(ttm));
    cur = endMoves = endBadCaptures = moves;
}

MovePicker::MovePicker(const Position& p, Move ttm, const ButterflyHistory* mh, const CaptureHistory* ch,
                       const PieceToHistory** contHist, bool checks)
    : pos(p), mainHistory(mh), captureHistory(ch), continuationHistory(contHist), ttMove(ttm),
      refutations{MOVE_NONE, MOVE_NONE, MOVE_NONE}, depth(0), genChecks(checks) {
    bool ttOk = ttm && pos.pseudo_legal(ttm) &&
                (pos.checkers() || pos.capture_or_promotion(ttm) || (checks && pos.gives_check(ttm)));
    stage = (pos.checkers() ? EVASION_TT : QS_TT) + !ttOk;
    cur = endMoves = endBadCaptures = moves;
}

template<GenType Type>
void MovePicker::score() {
    Color us = pos.side_to_move();
    for (ExtMove* m = cur; m < endMoves; ++m) {
        Move mv = m->move;
        Square to = to_sq(mv);
        Piece pc = pos.moved_piece(mv);
        if constexpr (Type == CAPTURES) {
            PieceType captured = type_of(mv) == EN_PASSANT ? PAWN : type_of(pos.piece_on(to));
            m->value = 7 * PieceValue[captured] + (*captureHistory)[pc][to][captured] / 16;
            if (type_of(mv) == PROMOTION && promotion_type(mv) == QUEEN) m->value += 7 * (QueenValue - PawnValue);
        } else if constexpr (Type == QUIETS) {
            m->value = 2 * (*mainHistory)[us][from_to(mv)] + (*continuationHistory[0])[pc][to] +
                       (*continuationHistory[1])[pc][to];
            if (type_of(mv) == PROMOTION) m->value -= 40000;  // underpromotions last
        } else {  // EVASIONS
            if (pos.capture(mv)) {
                PieceType captured = type_of(mv) == EN_PASSANT ? PAWN : type_of(pos.piece_on(to));
                m->value = (1 << 28) + PieceValue[captured] - int(type_of(pc));
            } else
                m->value = (*mainHistory)[us][from_to(mv)] + (*continuationHistory[0])[pc][to];
        }
    }
}

Move MovePicker::next_move(bool skipQuiets) {
    while (true) {
        switch (stage) {
        case MAIN_TT:
        case EVASION_TT:
        case QS_TT:
            ++stage;
            return ttMove;

        case CAPTURE_INIT:
        case QCAPTURE_INIT:
            cur = endBadCaptures = moves;
            endMoves = generate<CAPTURES>(pos, cur);
            score<CAPTURES>();
            ++stage;
            break;

        case GOOD_CAPTURE:
            while (cur < endMoves) {
                std::swap(*std::max_element(cur, endMoves,
                                            [](const ExtMove& a, const ExtMove& b) { return a.value < b.value; }),
                          *cur);
                ExtMove em = *cur++;
                if (em.move == ttMove) continue;
                if (pos.see_ge(em.move, -em.value / 18)) return em.move;
                *endBadCaptures++ = em;  // losing capture: try it after the quiets
            }
            ++stage;
            refIdx = 0;
            break;

        case REFUTATION:
            while (refIdx < 3) {
                Move m = refutations[refIdx++];
                if (m == MOVE_NONE || m == ttMove || pos.capture_or_promotion(m) || !pos.pseudo_legal(m)) continue;
                if (refIdx >= 2 && m == refutations[0]) continue;
                if (refIdx == 3 && m == refutations[1]) continue;
                return m;
            }
            ++stage;
            break;

        case QUIET_INIT:
            if (!skipQuiets) {
                cur = endBadCaptures;
                endMoves = generate<QUIETS>(pos, cur);
                score<QUIETS>();
                partial_insertion_sort(cur, endMoves, -3000 * depth);
            }
            ++stage;
            break;

        case QUIET:
            if (!skipQuiets)
                while (cur < endMoves) {
                    Move m = (cur++)->move;
                    if (m != ttMove && m != refutations[0] && m != refutations[1] && m != refutations[2]) return m;
                }
            ++stage;
            cur = moves;
            endMoves = endBadCaptures;
            break;

        case BAD_CAPTURE:
            while (cur < endMoves) {
                Move m = (cur++)->move;
                if (m != ttMove) return m;
            }
            return MOVE_NONE;

        case EVASION_INIT:
            cur = moves;
            endMoves = generate<EVASIONS>(pos, cur);
            score<EVASIONS>();
            ++stage;
            break;

        case EVASION:
        case QCAPTURE:
            while (cur < endMoves) {
                std::swap(*std::max_element(cur, endMoves,
                                            [](const ExtMove& a, const ExtMove& b) { return a.value < b.value; }),
                          *cur);
                Move m = (cur++)->move;
                if (m != ttMove) return m;
            }
            if (stage == EVASION || !genChecks) return MOVE_NONE;
            ++stage;
            break;

        case QCHECK_INIT: {
            cur = moves;
            ExtMove* last = generate<QUIETS>(pos, cur);
            endMoves = cur;
            for (ExtMove* r = cur; r < last; ++r)
                if (r->move != ttMove && type_of(r->move) != PROMOTION && pos.gives_check(r->move)) *endMoves++ = *r;
            ++stage;
            break;
        }

        case QCHECK:
            if (cur < endMoves) return (cur++)->move;
            return MOVE_NONE;

        default:
            return MOVE_NONE;
        }
    }
}

}  // namespace teko
