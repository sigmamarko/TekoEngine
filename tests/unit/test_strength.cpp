// TekoEngine - multi-line search and the strength limit.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

#include <set>

#include "movegen.h"
#include "position.h"
#include "search.h"
#include "test.h"
#include "tt.h"

using namespace teko;

namespace {
const char* MiddleFEN = "r1bq1rk1/pp2bppp/2n1pn2/3p4/2PP4/2N2N2/PP2BPPP/R2QKB1R w KQ - 0 9";

SearchResult search_nodes(const Position& pos, uint64_t nodes) {
    SearchLimits limits;
    limits.startTime = now();
    limits.nodes = nodes;
    return Search::run(pos, limits);
}
}  // namespace

TEST(multipv_finds_distinct_lines_best_first) {
    Position pos;
    pos.set(MiddleFEN);
    const bool book = Threads.useBook;
    Threads.useBook = false;
    Threads.multiPV = 3;
    TT.clear();
    SearchResult r = search_nodes(pos, 60000);
    const auto& rm = Threads.main()->rootMoves;
    CHECK(rm.size() >= 3);
    CHECK(rm[0].pv[0] != rm[1].pv[0] && rm[1].pv[0] != rm[2].pv[0] && rm[0].pv[0] != rm[2].pv[0]);
    CHECK(rm[0].score >= rm[1].score && rm[1].score >= rm[2].score);
    CHECK(r.bestMove == rm[0].pv[0]);
    Threads.multiPV = 1;
    Threads.useBook = book;
}

TEST(skill_limit_plays_varied_legal_moves_within_its_budget) {
    Position pos;
    pos.set(MiddleFEN);
    const bool book = Threads.useBook;
    Threads.useBook = false;
    Threads.skill = 0;
    const Search::SkillParams sp = Search::skill_params(0);
    std::set<Move> played;
    for (int i = 0; i < 40; ++i) {
        SearchResult r = search_nodes(pos, 0);
        CHECK(MoveList<LEGAL>(pos).contains(r.bestMove));
        CHECK_MSG(r.nodes < sp.nodes + 2000, "nodes " << r.nodes);
        played.insert(r.bestMove);
    }
    CHECK_MSG(played.size() >= 4, "distinct moves " << played.size());
    Threads.skill = 100;
    Threads.useBook = book;
}

TEST(skill_parameters_and_elo_map_are_monotonic) {
    for (int s = 1; s <= 100; ++s) {
        const Search::SkillParams a = Search::skill_params(s - 1), b = Search::skill_params(s);
        CHECK(a.nodes <= b.nodes && a.lines >= b.lines && a.noise >= b.noise);
    }
    int last = -1;
    for (int elo = Search::MinElo; elo <= Search::MaxElo; elo += 50) {
        const int s = Search::skill_for_elo(elo);
        CHECK(s >= 0 && s <= 100 && s >= last);
        last = s;
    }
    CHECK(Search::skill_for_elo(Search::MaxElo) == 100);
}
