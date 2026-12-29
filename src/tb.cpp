// TekoEngine - tb.cpp
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

#include "tb.h"

#include <algorithm>

#include "misc.h"
#include "search.h"

#ifdef TEKO_HAS_FATHOM
extern "C" {
#include "tbprobe.h"
}
#endif

namespace teko {
namespace Tablebases {

#ifdef TEKO_HAS_FATHOM

namespace {
int MaxCardinality = 0;

struct FathomPos {
    uint64_t white, black, kings, queens, rooks, bishops, knights, pawns;
    unsigned rule50, castling, ep;
    bool turn;
};

FathomPos to_fathom(const Position& pos) {
    return {pos.pieces(WHITE),
            pos.pieces(BLACK),
            pos.pieces(KING),
            pos.pieces(QUEEN),
            pos.pieces(ROOK),
            pos.pieces(BISHOP),
            pos.pieces(KNIGHT),
            pos.pieces(PAWN),
            unsigned(pos.rule50_count()),
            unsigned(pos.castling_rights()),
            pos.ep_square() == SQ_NONE ? 0u : unsigned(pos.ep_square()),
            pos.side_to_move() == WHITE};
}

PieceType promo_type(unsigned p) {
    switch (p) {
    case TB_PROMOTES_QUEEN: return QUEEN;
    case TB_PROMOTES_ROOK: return ROOK;
    case TB_PROMOTES_BISHOP: return BISHOP;
    case TB_PROMOTES_KNIGHT: return KNIGHT;
    default: return NO_PIECE_TYPE;
    }
}

bool same_move(Move m, TbMove tm) {
    if (from_sq(m) != Square(TB_MOVE_FROM(tm)) || to_sq(m) != Square(TB_MOVE_TO(tm))) return false;
    PieceType pt = promo_type(TB_MOVE_PROMOTES(tm));
    return pt == NO_PIECE_TYPE ? type_of(m) != PROMOTION : (type_of(m) == PROMOTION && promotion_type(m) == pt);
}
}  // namespace

int max_cardinality() { return MaxCardinality; }

void init(const std::string& path) {
    static bool initialised = false;
    if (initialised) {
        tb_free();
        initialised = false;
        MaxCardinality = 0;
    }
    if (path.empty() || path == "<empty>") return;
    if (!tb_init(path.c_str())) {
        sync_println("info string could not load Syzygy tables from " + path);
        return;
    }
    initialised = true;
    MaxCardinality = int(TB_LARGEST);
    sync_println("info string found Syzygy tables up to " + std::to_string(MaxCardinality) + " pieces");
}

bool probe_wdl(const Position& pos, WDLScore& result) {
    FathomPos f = to_fathom(pos);
    unsigned r = tb_probe_wdl(f.white, f.black, f.kings, f.queens, f.rooks, f.bishops, f.knights, f.pawns, f.rule50,
                              f.castling, f.ep, f.turn);
    if (r == TB_RESULT_FAILED) return false;
    result = WDLScore(int(r) - 2);  // TB_LOSS..TB_WIN = 0..4
    return true;
}

bool rank_root_moves(const Position& pos, std::vector<RootMove>& rootMoves, bool useRule50, bool& dtzUsed) {
    dtzUsed = false;
    if (!MaxCardinality || pos.count_all() > MaxCardinality || pos.castling_rights()) return false;

    FathomPos f = to_fathom(pos);
    static unsigned results[TB_MAX_MOVES];  // root probing happens on one thread
    unsigned r = tb_probe_root(f.white, f.black, f.kings, f.queens, f.rooks, f.bishops, f.knights, f.pawns, f.rule50,
                               f.castling, f.ep, f.turn, results);
    if (r == TB_RESULT_FAILED || r == TB_RESULT_CHECKMATE || r == TB_RESULT_STALEMATE) return false;
    dtzUsed = true;

    // Rank: fastest win > slower win > draw > longest loss > faster loss.
    // Maximising the distance-to-zero when lost is the "longest resistance"
    // a defender wants: it gives the opponent the most chances to go wrong
    // or to run into the 50-move rule.
    for (RootMove& rm : rootMoves) rm.tbRanked = false;
    for (unsigned i = 0; i < TB_MAX_MOVES && results[i] != TB_RESULT_FAILED; ++i) {
        unsigned res = results[i];
        unsigned wdl = TB_GET_WDL(res);
        int dtz = int(TB_GET_DTZ(res));
        if (!useRule50) wdl = wdl == TB_CURSED_WIN ? TB_WIN : wdl == TB_BLESSED_LOSS ? TB_LOSS : wdl;
        int rank = wdl == TB_WIN           ? 1000 - dtz
                 : wdl == TB_CURSED_WIN    ? 500 - dtz
                 : wdl == TB_DRAW          ? 0
                 : wdl == TB_BLESSED_LOSS  ? -500 + dtz
                                           : -1000 + dtz;
        TbMove tm = TbMove((TB_GET_FROM(res) << 6) | TB_GET_TO(res) | (TB_GET_PROMOTES(res) << 12));
        for (RootMove& rm : rootMoves)
            if (same_move(rm.pv[0], tm)) {
                rm.tbRanked = true;
                rm.tbRank = rank;
            }
    }
    for (const RootMove& rm : rootMoves)
        if (!rm.tbRanked) return false;  // inconsistent: do not filter

    int best = std::max_element(rootMoves.begin(), rootMoves.end(), [](const RootMove& a, const RootMove& b) {
                   return a.tbRank < b.tbRank;
               })->tbRank;
    rootMoves.erase(std::remove_if(rootMoves.begin(), rootMoves.end(),
                                   [best](const RootMove& rm) { return rm.tbRank < best; }),
                    rootMoves.end());
    return true;
}

#else  // no Fathom: tablebases unavailable

int max_cardinality() { return 0; }
void init(const std::string& path) {
    if (!path.empty() && path != "<empty>") sync_println("info string this build has no Syzygy support");
}
bool probe_wdl(const Position&, WDLScore&) { return false; }
bool rank_root_moves(const Position&, std::vector<RootMove>&, bool, bool& dtzUsed) {
    dtzUsed = false;
    return false;
}

#endif

}  // namespace Tablebases
}  // namespace teko
