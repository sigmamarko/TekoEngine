// TekoEngine - datagen.cpp: self-play data generation for evaluation tuning.
//
//   datagen games <N> nodes <M> seed <S> out <file> [book <epd>] [random <R>]
//
// Plays N games against itself with M nodes per move (defensive layer off, so
// the labels are unbiased), starting from random book positions plus R random
// plies. Quiet positions (not in check, best move not a capture/promotion,
// |score| below 15 pawns) are written as
//     <fen> | <result from white's view: 1.0 / 0.5 / 0.0> | <score, white's view>
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "defense.h"
#include "misc.h"
#include "movegen.h"
#include "position.h"
#include "search.h"
#include "tt.h"

namespace teko {

void datagen(std::istringstream& is) {
    int games = 100, nodes = 5000, randomPlies = 4;
    uint64_t seed = 1;
    std::string out = "data.txt", book;
    std::string tok;
    while (is >> tok) {
        if (tok == "games") is >> games;
        else if (tok == "nodes") is >> nodes;
        else if (tok == "seed") is >> seed;
        else if (tok == "out") is >> out;
        else if (tok == "book") is >> book;
        else if (tok == "random") is >> randomPlies;
    }

    std::vector<std::string> fens;
    if (!book.empty()) {
        std::ifstream bf(book);
        std::string line;
        while (std::getline(bf, line)) {
            auto f = split(line);
            if (f.size() >= 4) fens.push_back(f[0] + " " + f[1] + " " + f[2] + " " + f[3] + " 0 1");
        }
    }

    DefenseConfig saved = Defense;
    Defense.enabled = false;
    bool savedBook = Threads.useBook;
    Threads.useBook = false;
    PRNG rng(seed * 6364136223846793005ULL + 1442695040888963407ULL);
    std::ofstream os(out, std::ios::app);
    const char* StartFEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
    uint64_t written = 0;
    TimePoint start = now();

    for (int g = 0; g < games; ++g) {
        Position pos;
        pos.set(fens.empty() ? StartFEN : fens[rng.rand<uint64_t>() % fens.size()]);
        int plies = int(rng.rand<uint64_t>() % uint64_t(randomPlies + 1));
        bool ok = true;
        for (int i = 0; i < plies; ++i) {
            MoveList<LEGAL> ml(pos);
            if (!ml.size()) {
                ok = false;
                break;
            }
            pos.do_move(ml.begin()[rng.rand<uint64_t>() % ml.size()].move);
        }
        if (!ok || !MoveList<LEGAL>(pos).size()) continue;

        TT.clear();
        Threads.clear();
        std::vector<std::pair<std::string, int>> records;
        double result = -1;
        int winStreak = 0, drawStreak = 0;
        int ply = 0;

        while (true) {
            MoveList<LEGAL> legal(pos);
            if (!legal.size()) {
                result = pos.checkers() ? (pos.side_to_move() == WHITE ? 0.0 : 1.0) : 0.5;
                break;
            }
            if (pos.rule50_count() >= 100 || pos.is_insufficient_material() || pos.is_threefold()) {
                result = 0.5;
                break;
            }
            if (ply >= 400) {
                result = 0.5;
                break;
            }

            SearchLimits lim;
            lim.nodes = uint64_t(nodes);
            lim.startTime = now();
            SearchResult r = Search::run(pos, lim);
            if (r.bestMove == MOVE_NONE) {
                result = 0.5;
                break;
            }
            int whiteScore = pos.side_to_move() == WHITE ? r.score : -r.score;

            // Adjudication
            winStreak = std::abs(whiteScore) >= 1000 ? winStreak + 1 : 0;
            if (winStreak >= 4) {
                result = whiteScore > 0 ? 1.0 : 0.0;
                break;
            }
            drawStreak = (ply > 80 && std::abs(whiteScore) <= 10) ? drawStreak + 1 : 0;
            if (drawStreak >= 10) {
                result = 0.5;
                break;
            }

            bool quiet = !pos.checkers() && !pos.capture_or_promotion(r.bestMove) && std::abs(whiteScore) < 1500;
            if (quiet && ply >= 6) records.emplace_back(pos.fen(), whiteScore);

            pos.do_move(r.bestMove);
            ++ply;
        }

        for (const auto& [fen, sc] : records) {
            os << fen << " | " << (result == 1.0 ? "1.0" : result == 0.0 ? "0.0" : "0.5") << " | " << sc << "\n";
            ++written;
        }
        if ((g + 1) % 50 == 0) {
            os.flush();
            sync_println("info string datagen " + std::to_string(g + 1) + "/" + std::to_string(games) + " games, " +
                         std::to_string(written) + " positions, " + std::to_string((now() - start) / 1000) + " s");
        }
    }
    Defense = saved;
    Threads.useBook = savedBook;
    sync_println("info string datagen done: " + std::to_string(written) + " positions written to " + out);
}

}  // namespace teko
