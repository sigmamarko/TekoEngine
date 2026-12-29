// TekoEngine - search.cpp
//
// Principal variation search with iterative deepening, aspiration windows,
// quiescence search, transposition table and the usual selectivity (null
// move, late move reductions, futility and SEE pruning, singular extensions).
//
// Defensive additions (each controlled by an option in defense.h):
//   * draws are scored with the engine's DrawValue (positive = draw-seeking);
//   * "paranoid" nodes: when the engine's king is under pressure and the
//     opponent is to move, the opponent's quiet attacking tries are neither
//     futility-pruned nor move-count-pruned, and its checks and king-zone
//     attacks are reduced less; with the engine to move, reverse futility
//     pruning is disabled;
//   * mate-threat extension when a null move search shows we would be mated;
//   * quiet checks at the first quiescence ply, so mating attacks are seen;
//   * panic time when the score drops between iterations.
//
// Copyright (C) 2026 sigmamarko
// Parts based on Stockfish, Copyright (C) 2004-2021 The Stockfish developers
// (see THIRD_PARTY.md)
// SPDX-License-Identifier: GPL-3.0-or-later

#include "search.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <map>
#include <sstream>
#include <thread>

#include "book.h"
#include "defense.h"
#include "movegen.h"
#include "tb.h"

namespace teko {

ThreadPool Threads;

namespace {

int Reductions[MAX_MOVES];
DefenseConfig SearchCfg;  // snapshot of the defensive settings for the current search

inline int reduction(bool improving, int depth, int moveCount) {
    int r = Reductions[std::min(depth, MAX_MOVES - 1)] * Reductions[std::min(moveCount, MAX_MOVES - 1)];
    return (r + 534) / 1024 + (!improving && r > 904);
}

inline int futility_move_count(bool improving, int depth) { return (3 + depth * depth) / (2 - improving); }
inline Value futility_margin(int depth, bool improving) { return 165 * (depth - improving); }
inline int stat_bonus(int depth) { return std::min(6 * depth * depth + 229 * depth - 215, 2000); }

constexpr Key BlackRootSalt = 0x9E3779B97F4A7C15ULL;

inline PieceType captured_type(const Position& pos, Move m) {
    return type_of(m) == EN_PASSANT ? PAWN : type_of(pos.piece_on(to_sq(m)));
}

// A standard normal random number (Box-Muller), for the strength limit.
double gaussian(PRNG& rng) {
    const double u1 = (double(rng.rand<uint64_t>() >> 11) + 0.5) * 0x1.0p-53;
    const double u2 = double(rng.rand<uint64_t>() >> 11) * 0x1.0p-53;
    return std::sqrt(-2.0 * std::log(u1)) * std::cos(6.283185307179586 * u2);
}

void update_pv(Move* pv, Move move, const Move* childPv) {
    for (*pv++ = move; childPv && *childPv != MOVE_NONE;) *pv++ = *childPv++;
    *pv = MOVE_NONE;
}

void update_continuation_histories(Stack* ss, Piece pc, Square to, int bonus) {
    for (int i : {1, 2, 4}) {
        if (ss->inCheck && i > 2) break;
        if (is_ok((ss - i)->currentMove)) update_history((*(ss - i)->continuationHistory)[pc][to], bonus);
    }
}

std::string pv_info(const SearchThread& th, int depth, size_t line = 0) {
    const RootMove& rm = th.rootMoves[line];
    TimePoint elapsed = std::max<TimePoint>(1, now() - Threads.limits.startTime);
    uint64_t nodes = Threads.nodes_searched();
    Value v = rm.score != -VALUE_INFINITE ? rm.score : rm.previousScore;
    std::ostringstream ss;
    ss << "info depth " << depth << " seldepth " << rm.selDepth << " multipv " << line + 1 << " score " << Search::score_to_uci(v)
       << " nodes " << nodes << " nps " << nodes * 1000 / uint64_t(elapsed) << " hashfull " << TT.hashfull()
       << " tbhits " << Threads.tb_hits() << " time " << elapsed << " pv";
    for (Move m : rm.pv) ss << " " << move_to_uci(m);
    return ss.str();
}

}  // namespace

namespace Search {

void init() {
    for (int i = 1; i < MAX_MOVES; ++i) Reductions[i] = int(21.9 * std::log(i));
}

std::string score_to_uci(Value v) {
    if (std::abs(v) >= VALUE_MATE_IN_MAX_PLY && std::abs(v) <= VALUE_MATE)
        return "mate " + std::to_string(v > 0 ? (VALUE_MATE - v + 1) / 2 : -(VALUE_MATE + v) / 2);
    return "cp " + std::to_string(v);
}

SearchResult run(const Position& pos, const SearchLimits& limits) {
    Threads.start_thinking(pos, limits, true);
    Threads.wait_for_search_finished();
    return Threads.last_result();
}

SkillParams skill_params(int skill) {
    const double x = std::clamp(skill, 0, 100) / 100.0;
    SkillParams p;
    p.nodes = uint64_t(200.0 * std::pow(3000.0, x));       // 200 nodes up to 600,000
    p.lines = size_t(4 + std::lround(16.0 * (1 - x) * (1 - x)));  // 20 candidate moves down to 4
    p.noise = 200.0 * std::pow(1 - x, 1.5);                // 200 centipawns down to 0
    return p;
}

// Measured strength of Skill values on Stockfish's limited-strength scale
// (tools/calibrate_strength.py; docs/RESULTS.md, section 7), in increasing
// order. Skill 100 is full strength, measured before at 10s+0.1s. Elo in
// between is interpolated linearly.
namespace {
constexpr int SkillElo[][2] = {{0, 375},   {10, 473},  {20, 670},  {25, 833},  {30, 890},
                               {35, 1037}, {40, 1174}, {45, 1332}, {50, 1420}, {60, 1861},
                               {70, 2283}, {80, 2550}, {90, 2743}, {100, 3100}};
}

int skill_for_elo(int elo) {
    constexpr size_t n = sizeof(SkillElo) / sizeof(SkillElo[0]);
    if (elo <= SkillElo[0][1]) return SkillElo[0][0];
    for (size_t i = 1; i < n; ++i)
        if (elo <= SkillElo[i][1]) {
            const int s0 = SkillElo[i - 1][0], e0 = SkillElo[i - 1][1], s1 = SkillElo[i][0], e1 = SkillElo[i][1];
            return s0 + int(std::lround(double(elo - e0) * (s1 - s0) / double(e1 - e0)));
        }
    return SkillElo[n - 1][0];
}

}  // namespace Search

// ---------------------------------------------------------------------------
// Threads
// ---------------------------------------------------------------------------
#ifdef TEKO_SINGLE_THREAD
// Single-threaded build (WebAssembly without shared memory): there is one
// search thread object and searches run synchronously on the caller's thread.
SearchThread::SearchThread(size_t index) : idx(index) {
    clear();
    searching = false;
}

SearchThread::~SearchThread() {}
#else
SearchThread::SearchThread(size_t index) : idx(index) {
    clear();
    thread = BigStackThread([this] { idle_loop(); });
    wait_for_search_finished();
}

SearchThread::~SearchThread() {
    {
        std::lock_guard<std::mutex> lk(mutex);
        exit = true;
        searching = true;
    }
    cv.notify_one();
    thread.join();
}
#endif

void SearchThread::clear() {
    std::memset(mainHistory, 0, sizeof(mainHistory));
    std::memset(captureHistory, 0, sizeof(captureHistory));
    std::memset(continuationHistory, 0, sizeof(continuationHistory));
    for (auto& row : counterMoves)
        for (auto& m : row) m = MOVE_NONE;
    evaluator.clear();
}

#ifdef TEKO_SINGLE_THREAD
void SearchThread::start_searching() {
    if (idx == 0) main_search();
    else search();
}

void SearchThread::wait_for_search_finished() {}

void SearchThread::idle_loop() {}
#else
void SearchThread::start_searching() {
    std::lock_guard<std::mutex> lk(mutex);
    searching = true;
    cv.notify_one();
}

void SearchThread::wait_for_search_finished() {
    std::unique_lock<std::mutex> lk(mutex);
    cv.wait(lk, [&] { return !searching; });
}

void SearchThread::idle_loop() {
    while (true) {
        std::unique_lock<std::mutex> lk(mutex);
        searching = false;
        cv.notify_one();
        cv.wait(lk, [&] { return searching; });
        if (exit) return;
        lk.unlock();
        if (idx == 0) main_search();
        else search();
    }
}
#endif

ThreadPool::~ThreadPool() { set(0); }

void ThreadPool::set(size_t n) {
#ifdef TEKO_SINGLE_THREAD
    n = std::min<size_t>(n, 1);
#endif
    if (!threads.empty()) main()->wait_for_search_finished();
    for (SearchThread* th : threads) delete th;
    threads.clear();
    for (size_t i = 0; i < n; ++i) threads.push_back(new SearchThread(i));
}

void ThreadPool::clear() {
    for (SearchThread* th : threads) th->clear();
}

uint64_t ThreadPool::nodes_searched() const {
    uint64_t n = 0;
    for (const SearchThread* th : threads) n += th->nodes.load(std::memory_order_relaxed);
    return n;
}

uint64_t ThreadPool::tb_hits() const {
    uint64_t n = 0;
    for (const SearchThread* th : threads) n += th->tbHits.load(std::memory_order_relaxed);
    return n;
}

void ThreadPool::wait_for_search_finished() { main()->wait_for_search_finished(); }

void ThreadPool::ponderhit() { ponder = false; }

void ThreadPool::start_thinking(const Position& pos, const SearchLimits& lim, bool quiet) {
    main()->wait_for_search_finished();
    stop = false;
    ponder = lim.ponder;
    limits = lim;
    silent = quiet;
    result = SearchResult{};
    SearchCfg = Defense;

    std::vector<RootMove> rootMoves;
    for (const auto& em : MoveList<LEGAL>(pos))
        if (limits.searchmoves.empty() ||
            std::find(limits.searchmoves.begin(), limits.searchmoves.end(), em.move) != limits.searchmoves.end())
            rootMoves.emplace_back(em.move);

    // Tablebases at the root: keep only the moves that preserve the best
    // result (and, when lost, resist longest).
    tbCardinality = std::min(Tablebases::max_cardinality(), tbProbeLimit);
    rootInTB = false;
    bool dtzUsed = false;
    if (tbCardinality && !rootMoves.empty() && pos.count_all() <= tbCardinality &&
        Tablebases::rank_root_moves(pos, rootMoves, tbUseRule50, dtzUsed)) {
        rootInTB = true;
        tbCardinality = 0;
    }

    // Multi-line search, and the strength limit (a node budget and candidate lines)
    searchLines = std::max<size_t>(1, std::min(multiPV, rootMoves.size()));
    main()->lastLines.clear();
    if (skill < 100 && !rootMoves.empty()) {
        const Search::SkillParams sp = Search::skill_params(skill);
        searchLines = std::max(searchLines, std::min(sp.lines, rootMoves.size()));
        limits.nodes = limits.nodes ? std::min<uint64_t>(limits.nodes, sp.nodes) : sp.nodes;
    }

    Color us = pos.side_to_move();
    Key salt = SearchCfg.asymmetric() && us == BLACK ? BlackRootSalt : 0;
    for (SearchThread* th : threads) {
        th->nodes = 0;
        th->tbHits = 0;
        th->rootDepth = th->completedDepth = 0;
        th->selDepth = 0;
        th->nmpMinPly = 0;
        th->pvIdx = 0;
        th->rootMoves = rootMoves;
        th->rootPos = pos;
        th->rootColor = us;
        th->rootSalt = salt;
        th->evaluator.configure(us, SearchCfg);
    }
    main()->tm.init(limits, us, pos.game_ply(), moveOverhead);
    main()->callsCnt = 0;
    TT.new_search();
    main()->start_searching();
}

// ---------------------------------------------------------------------------
// Main thread: starts the helpers, runs its own search, picks the result.
// ---------------------------------------------------------------------------
void SearchThread::main_search() {
    if (rootMoves.empty()) {
        rootMoves.emplace_back(MOVE_NONE);
        if (!Threads.silent)
            sync_println("info depth 0 score " +
                         Search::score_to_uci(rootPos.checkers() ? -VALUE_MATE : VALUE_DRAW));
    } else {
        // Opening book
        bool bookMove = false;
        if (Threads.useBook && !Threads.limits.infinite && Threads.limits.searchmoves.empty()) {
            Move bm = Book::probe(rootPos);
            auto it = std::find(rootMoves.begin(), rootMoves.end(), bm);
            if (bm != MOVE_NONE && it != rootMoves.end()) {
                std::swap(rootMoves[0], *it);
                rootMoves[0].score = VALUE_DRAW;
                bookMove = true;
                if (!Threads.silent) sync_println("info string book move " + move_to_uci(bm));
            }
        }
        if (!bookMove) {
            for (SearchThread* th : Threads.threads)
                if (th != this) th->start_searching();
            search();
        }
    }

    // In ponder or infinite mode we may not output a move before being told to.
    // (A single-threaded build cannot be interrupted, so it returns at once.)
#ifndef TEKO_SINGLE_THREAD
    while (!Threads.stop && (Threads.ponder || Threads.limits.infinite))
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
#endif

    Threads.stop = true;
    for (SearchThread* th : Threads.threads)
        if (th != this) th->wait_for_search_finished();

    // Pick the best thread: votes weighted by depth and score (Lazy SMP).
    SearchThread* best = this;
    if (Threads.size() > 1 && rootMoves[0].pv[0] != MOVE_NONE && !Threads.limits.depth) {
        std::map<Move, int64_t> votes;
        Value minScore = VALUE_NONE;
        for (SearchThread* th : Threads.threads)
            if (th->completedDepth > 0) minScore = std::min(minScore, th->rootMoves[0].score);
        for (SearchThread* th : Threads.threads)
            if (th->completedDepth > 0)
                votes[th->rootMoves[0].pv[0]] += int64_t(th->rootMoves[0].score - minScore + 14) * th->completedDepth;
        for (SearchThread* th : Threads.threads) {
            Value bs = best->rootMoves[0].score, ts = th->rootMoves[0].score;
            if (th->completedDepth == 0) continue;
            if (std::abs(bs) >= VALUE_TB_WIN_IN_MAX_PLY) {
                if (ts > bs) best = th;
            } else if (ts >= VALUE_TB_WIN_IN_MAX_PLY ||
                       (ts > VALUE_TB_LOSS_IN_MAX_PLY &&
                        votes[th->rootMoves[0].pv[0]] > votes[best->rootMoves[0].pv[0]]))
                best = th;
        }
    }

    // Strength limit: one of the top lines of the last full iteration, picked
    // after adding Gaussian noise to their scores. Mates count as 15 pawns, so
    // the weakest levels can miss one too.
    const RootMove* chosen = &best->rootMoves[0];
    if (Threads.skill < 100 && !lastLines.empty()) {
        static PRNG rng(uint64_t(now()) ^ 0x5DEECE66DULL);
        const double noise = Search::skill_params(Threads.skill).noise;
        double top = -1e18;
        for (const RootMove& line : lastLines) {
            const double s = std::clamp(int(line.score), -1500, 1500) + noise * gaussian(rng);
            if (s > top) {
                top = s;
                chosen = &line;
            }
        }
    }
    const RootMove& rm = *chosen;
    SearchResult& res = Threads.result;
    res.bestMove = rm.pv[0];
    res.ponderMove = rm.pv.size() > 1 ? rm.pv[1] : MOVE_NONE;
    res.score = rm.score != -VALUE_INFINITE ? rm.score : rm.previousScore;
    res.depth = best->completedDepth;
    res.nodes = Threads.nodes_searched();
    res.pv = rm.pv;

    if (!Threads.silent) {
        if (best != this && rm.pv[0] != MOVE_NONE) sync_println(pv_info(*best, best->completedDepth));
        std::string out = "bestmove " + move_to_uci(res.bestMove);
        if (res.ponderMove != MOVE_NONE) out += " ponder " + move_to_uci(res.ponderMove);
        sync_println(out);
    }
}

void SearchThread::check_time() {
    if (--callsCnt > 0) return;
    callsCnt = Threads.limits.nodes ? int(std::clamp<uint64_t>(Threads.limits.nodes / 1024, 1, 1024)) : 1024;
    if (Threads.ponder || completedDepth < 1) return;

    TimePoint elapsed = tm.elapsed();
    const SearchLimits& lim = Threads.limits;
    if ((lim.use_time_management() && elapsed >= tm.maximum()) ||
        (lim.movetime && elapsed >= lim.movetime - std::min<TimePoint>(Threads.moveOverhead, lim.movetime / 2)) ||
        (lim.nodes && Threads.nodes_searched() >= lim.nodes))
        Threads.stop = true;
}

// ---------------------------------------------------------------------------
// Iterative deepening (all threads)
// ---------------------------------------------------------------------------
void SearchThread::search() {
    Stack stack[MAX_PLY + 10];
    Stack* ss = stack + 7;
    Move pv[MAX_PLY + 1];
    std::memset(static_cast<void*>(stack), 0, sizeof(stack));
    for (int i = 7; i > 0; --i) {
        (ss - i)->continuationHistory = &continuationHistory[NO_PIECE][0];
        (ss - i)->staticEval = VALUE_NONE;
    }
    for (int i = 0; i <= MAX_PLY + 2; ++i) (ss + i)->ply = i;
    ss->pv = pv;

    const bool isMain = idx == 0;
    Value bestValue = -VALUE_INFINITE, alpha = -VALUE_INFINITE, beta = VALUE_INFINITE, delta = VALUE_INFINITE;
    Value recentScores[4] = {VALUE_NONE, VALUE_NONE, VALUE_NONE, VALUE_NONE};
    if (isMain) {
        bestMoveChanges = 0;
        lastBestMove = MOVE_NONE;
        lastBestMoveDepth = 0;
    }

    while (++rootDepth < MAX_PLY && !Threads.stop && !(Threads.limits.depth && isMain && rootDepth > Threads.limits.depth)) {
        if (isMain) bestMoveChanges /= 2;
        for (RootMove& rm : rootMoves) rm.previousScore = rm.score;
        selDepth = 0;
        const size_t lines = std::min(Threads.searchLines, rootMoves.size());

        // One aspiration search per line (MultiPV): line k leaves out the
        // moves of lines 0 to k-1.
        for (pvIdx = 0; pvIdx < lines && !Threads.stop; ++pvIdx) {
            if (rootDepth >= 4) {
                Value prev = rootMoves[pvIdx].averageScore;
                delta = 16 + std::min(std::abs(prev), 2000) / 40;
                alpha = std::max(prev - delta, -VALUE_INFINITE);
                beta = std::min(prev + delta, VALUE_INFINITE);
            } else {
                alpha = -VALUE_INFINITE;
                beta = VALUE_INFINITE;
            }

            int failedHighCnt = 0;
            while (true) {
                int adjustedDepth = std::max(1, rootDepth - failedHighCnt);
                bestValue = search<Root>(rootPos, ss, alpha, beta, adjustedDepth, false);
                std::stable_sort(rootMoves.begin() + pvIdx, rootMoves.end());
                if (Threads.stop) break;

                if (isMain && !Threads.silent && (bestValue <= alpha || bestValue >= beta) && tm.elapsed() > 3000)
                    sync_println(pv_info(*this, rootDepth));

                if (bestValue <= alpha) {
                    beta = (alpha + beta) / 2;
                    alpha = std::max(bestValue - delta, -VALUE_INFINITE);
                    failedHighCnt = 0;
                } else if (bestValue >= beta) {
                    beta = std::min(bestValue + delta, VALUE_INFINITE);
                    ++failedHighCnt;
                } else
                    break;
                delta += delta / 3;
            }
            std::stable_sort(rootMoves.begin(), rootMoves.begin() + pvIdx + 1);
        }

        if (!Threads.stop) completedDepth = rootDepth;
        if (isMain && !Threads.silent && !Threads.stop)
            for (size_t i = 0; i < lines; ++i) sync_println(pv_info(*this, rootDepth, i));
        if (lines > 1 && !Threads.stop) bestValue = rootMoves[0].score;  // the best line, for the checks below
        if (isMain && (lines > 1 || Threads.skill < 100) && !Threads.stop)
            lastLines.assign(rootMoves.begin(), rootMoves.begin() + lines);

        if (Threads.limits.mate && bestValue >= VALUE_MATE_IN_MAX_PLY &&
            VALUE_MATE - bestValue <= 2 * Threads.limits.mate)
            Threads.stop = true;

        if (!isMain) continue;

        if (rootMoves[0].pv[0] != lastBestMove) {
            lastBestMove = rootMoves[0].pv[0];
            lastBestMoveDepth = rootDepth;
        }

        // Time management at the end of an iteration
        if (Threads.limits.use_time_management() && !Threads.stop && completedDepth == rootDepth) {
            double instability = 1.0 + 1.2 * bestMoveChanges;
            double stability = lastBestMoveDepth + 6 < completedDepth ? 0.7 : 1.0;
            double panic = 1.0;
            if (SearchCfg.use_panic_time() && !is_decisive(bestValue)) {
                Value ref = VALUE_NONE;
                for (Value v : recentScores)
                    if (v != VALUE_NONE && !is_decisive(v)) ref = ref == VALUE_NONE ? v : std::max(ref, v);
                if (ref != VALUE_NONE && ref - bestValue >= 30)
                    panic = std::clamp(1.0 + (ref - bestValue) / 100.0, 1.0, 2.5);
            }
            double total = double(tm.optimum()) * instability * stability * panic;
            if (rootMoves.size() == 1) total = std::min(total, 0.2 * double(tm.optimum()));
            if (double(tm.elapsed()) > std::min(total, double(tm.maximum())) && !Threads.ponder) Threads.stop = true;
        }
        for (int i = 3; i > 0; --i) recentScores[i] = recentScores[i - 1];
        recentScores[0] = bestValue;
    }
}

// ---------------------------------------------------------------------------
// History updates
// ---------------------------------------------------------------------------
void SearchThread::update_quiet_stats(const Position& pos, Stack* ss, Move move, int bonus) {
    if (ss->killers[0] != move) {
        ss->killers[1] = ss->killers[0];
        ss->killers[0] = move;
    }
    Color us = pos.side_to_move();
    update_history(mainHistory[us][from_to(move)], bonus);
    update_continuation_histories(ss, pos.moved_piece(move), to_sq(move), bonus);
    if (is_ok((ss - 1)->currentMove)) {
        Square prevSq = to_sq((ss - 1)->currentMove);
        counterMoves[pos.piece_on(prevSq)][prevSq] = move;
    }
}

void SearchThread::update_all_stats(const Position& pos, Stack* ss, Move bestMove, Square prevSq, Move* quiets,
                                    int quietCount, Move* captures, int captureCount, int depth) {
    Color us = pos.side_to_move();
    int bonus = stat_bonus(depth + 1);
    if (!pos.capture_or_promotion(bestMove)) {
        update_quiet_stats(pos, ss, bestMove, bonus);
        for (int i = 0; i < quietCount; ++i) {
            update_history(mainHistory[us][from_to(quiets[i])], -bonus);
            update_continuation_histories(ss, pos.moved_piece(quiets[i]), to_sq(quiets[i]), -bonus);
        }
    } else
        update_history(captureHistory[pos.moved_piece(bestMove)][to_sq(bestMove)][captured_type(pos, bestMove)], bonus);

    for (int i = 0; i < captureCount; ++i)
        update_history(captureHistory[pos.moved_piece(captures[i])][to_sq(captures[i])][captured_type(pos, captures[i])],
                       -bonus);
    (void)prevSq;
}

// ---------------------------------------------------------------------------
// Main search
// ---------------------------------------------------------------------------
template<NodeType NT>
Value SearchThread::search(Position& pos, Stack* ss, Value alpha, Value beta, int depth, bool cutNode) {
    constexpr bool PvNode = NT != NonPV;
    constexpr bool rootNode = NT == Root;

    if (depth <= 0) return qsearch<PvNode ? PV : NonPV>(pos, ss, alpha, beta, 0);

    Move pv[MAX_PLY + 1], quietsSearched[64], capturesSearched[32];
    int quietCount = 0, captureCount = 0, moveCount = 0;
    Value bestValue = -VALUE_INFINITE, maxValue = VALUE_INFINITE;
    Move bestMove = MOVE_NONE;

    if (idx == 0) check_time();
    add_node();
    if (PvNode && selDepth < ss->ply + 1) selDepth = ss->ply + 1;

    ss->inCheck = pos.checkers();
    const Color us = pos.side_to_move();
    ss->moveCount = 0;

    if (!rootNode) {
        if (Threads.stop.load(std::memory_order_relaxed) || pos.is_draw(ss->ply) || ss->ply >= MAX_PLY - 1)
            return (ss->ply >= MAX_PLY - 1 && !ss->inCheck) ? evaluator.evaluate(pos) : draw_value(pos);
        if (pos.is_insufficient_material()) return draw_value(pos);

        // Mate distance pruning
        alpha = std::max(mated_in(ss->ply), alpha);
        beta = std::min(mate_in(ss->ply + 1), beta);
        if (alpha >= beta) return alpha;
    }

    (ss + 1)->excludedMove = MOVE_NONE;
    (ss + 2)->killers[0] = (ss + 2)->killers[1] = MOVE_NONE;
    ss->doubleExtensions = rootNode ? 0 : (ss - 1)->doubleExtensions;
    const Square prevSq = is_ok((ss - 1)->currentMove) ? to_sq((ss - 1)->currentMove) : SQ_NONE;

    // Transposition table
    const Move excludedMove = ss->excludedMove;
    const Key posKey = pos.key() ^ rootSalt;
    TTData tte{};
    const bool ttHit = !excludedMove && TT.probe(posKey, tte);
    const Value ttValue = ttHit ? value_from_tt(tte.value, ss->ply, pos.rule50_count()) : VALUE_NONE;
    Move ttMove = rootNode ? rootMoves[pvIdx].pv[0] : ttHit ? tte.move : MOVE_NONE;
    if (ttMove && !rootNode && !pos.pseudo_legal(ttMove)) ttMove = MOVE_NONE;
    const bool ttCapture = ttMove && pos.capture_or_promotion(ttMove);
    if (!excludedMove) ss->ttPv = PvNode || (ttHit && tte.pv);

    if (!PvNode && ttHit && tte.depth >= depth && ttValue != VALUE_NONE &&
        (tte.bound & (ttValue >= beta ? BOUND_LOWER : BOUND_UPPER))) {
        if (ttMove && ttValue >= beta && !ttCapture) update_quiet_stats(pos, ss, ttMove, stat_bonus(depth));
        if (pos.rule50_count() < 90) return ttValue;
    }

    // Tablebase probe (only right after a capture or pawn move: rule50 == 0)
    if (!rootNode && !excludedMove && Threads.tbCardinality) {
        int pieces = pos.count_all();
        if (pieces <= Threads.tbCardinality && (pieces < Threads.tbCardinality || depth >= Threads.tbProbeDepth) &&
            pos.rule50_count() == 0 && !pos.castling_rights()) {
            Tablebases::WDLScore wdl;
            if (Tablebases::probe_wdl(pos, wdl)) {
                tbHits.store(tbHits.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
                int drawScore = Threads.tbUseRule50 ? 1 : 0;
                int w = int(wdl);
                Value value = w < -drawScore ? -VALUE_TB_WIN + ss->ply
                            : w > drawScore  ? VALUE_TB_WIN - ss->ply
                                             : draw_value(pos) + 2 * w * drawScore;
                Bound b = w < -drawScore ? BOUND_UPPER : w > drawScore ? BOUND_LOWER : BOUND_EXACT;
                if (b == BOUND_EXACT || (b == BOUND_LOWER ? value >= beta : value <= alpha)) {
                    TT.store(posKey, value_to_tt(value, ss->ply), ss->ttPv, b, std::min(MAX_PLY - 1, depth + 6),
                             MOVE_NONE, VALUE_NONE);
                    return value;
                }
                if (PvNode) {
                    if (b == BOUND_LOWER) {
                        bestValue = value;
                        alpha = std::max(alpha, bestValue);
                    } else
                        maxValue = value;
                }
            }
        }
    }

    // Static evaluation
    Value eval = VALUE_NONE;
    bool improving = false;
    bool mateThreat = false;
    if (ss->inCheck)
        ss->staticEval = VALUE_NONE;
    else {
        if (excludedMove)
            eval = ss->staticEval;
        else if (ttHit) {
            ss->staticEval = eval = tte.eval != VALUE_NONE ? tte.eval : evaluator.evaluate(pos);
            if (ttValue != VALUE_NONE && (tte.bound & (ttValue > eval ? BOUND_LOWER : BOUND_UPPER))) eval = ttValue;
        } else {
            ss->staticEval = eval = evaluator.evaluate(pos);
            TT.store(posKey, VALUE_NONE, ss->ttPv, BOUND_NONE, DEPTH_NONE, MOVE_NONE, eval);
        }
        improving = (ss - 2)->staticEval != VALUE_NONE   ? ss->staticEval > (ss - 2)->staticEval
                  : (ss - 4)->staticEval != VALUE_NONE ? ss->staticEval > (ss - 4)->staticEval
                                                       : true;
    }

    // Paranoid search (defensive layer): is the engine's king under pressure?
    bool paranoidOpp = false, paranoidOwn = false;
    if (SearchCfg.use_paranoid() && !rootNode && depth <= 8 && Eval::king_pressure(pos, rootColor) >= 7) {
        if (us != rootColor) paranoidOpp = true;
        else paranoidOwn = true;
    }

    if (!ss->inCheck) {
        // Razoring
        if (!PvNode && depth <= 3 && eval + 200 + 250 * depth < alpha) {
            Value v = qsearch<NonPV>(pos, ss, alpha - 1, alpha, 0);
            if (v < alpha) return v;
        }

        // Reverse futility pruning
        if (!PvNode && !paranoidOwn && depth < 9 && eval - futility_margin(depth, improving) >= beta &&
            eval < VALUE_KNOWN_WIN)
            return eval;

        // Null move pruning
        if (!PvNode && (ss - 1)->currentMove != MOVE_NULL && eval >= beta &&
            ss->staticEval >= beta - 20 * depth + 140 && !excludedMove && pos.non_pawn_material(us) &&
            ss->ply >= nmpMinPly && beta > VALUE_TB_LOSS_IN_MAX_PLY) {
            int R = std::min(int(eval - beta) / 200, 3) + depth / 3 + 4;
            ss->currentMove = MOVE_NULL;
            ss->continuationHistory = &continuationHistory[NO_PIECE][0];
            pos.do_null_move();
            Value nullValue = -search<NonPV>(pos, ss + 1, -beta, -beta + 1, depth - R, !cutNode);
            pos.undo_null_move();
            if (nullValue >= beta) {
                if (nullValue >= VALUE_TB_WIN_IN_MAX_PLY) nullValue = beta;
                if (nmpMinPly || depth < 14) return nullValue;
                // Verification search at high depth (zugzwang safety)
                nmpMinPly = ss->ply + 3 * (depth - R) / 4;
                Value v = search<NonPV>(pos, ss, beta - 1, beta, depth - R, false);
                nmpMinPly = 0;
                if (v >= beta) return nullValue;
            } else if (SearchCfg.use_mate_threat_ext() && nullValue <= VALUE_MATED_IN_MAX_PLY)
                mateThreat = true;
        }

        // Internal iterative reduction
        if (!ttMove && depth >= 4 && (PvNode || cutNode)) depth -= 1;
    }

    // Mate threat extension: if passing would get us mated, look deeper here.
    if (mateThreat && ss->ply < 2 * rootDepth) depth += 1;

    // Moves loop
    const PieceToHistory* contHist[] = {(ss - 1)->continuationHistory, (ss - 2)->continuationHistory};
    Move countermove = prevSq != SQ_NONE ? counterMoves[pos.piece_on(prevSq)][prevSq] : MOVE_NONE;
    MovePicker mp(pos, ttMove, depth, &mainHistory, &captureHistory, contHist, ss->killers, countermove);
    const Bitboard rootKingZone =
        paranoidOpp ? attacks_bb<KING>(pos.king_square(rootColor)) | square_bb(pos.king_square(rootColor)) : 0;

    bool moveCountPruning = false;
    Move move;
    while ((move = mp.next_move(moveCountPruning)) != MOVE_NONE) {
        if (move == excludedMove) continue;
        if (!pos.legal(move)) continue;
        if (rootNode && std::find(rootMoves.begin() + pvIdx, rootMoves.end(), move) == rootMoves.end()) continue;

        ss->moveCount = ++moveCount;
        if (rootNode && idx == 0 && !Threads.silent && tm.elapsed() > 3000)
            sync_println("info depth " + std::to_string(depth) + " currmove " + move_to_uci(move) +
                         " currmovenumber " + std::to_string(moveCount + int(pvIdx)));
        if (PvNode) (ss + 1)->pv = nullptr;

        int extension = 0;
        const bool capture = pos.capture_or_promotion(move);
        const Piece movedPiece = pos.moved_piece(move);
        const bool givesCheck = pos.gives_check(move);
        int newDepth = depth - 1;

        // Does this opponent move bear on the engine's king? (paranoid nodes only)
        bool kingAttack = false;
        if (paranoidOpp) {
            PieceType pt = type_of(movedPiece);
            Bitboard att = pt == PAWN ? pawn_attacks_bb(us, to_sq(move)) : attacks_bb(pt, to_sq(move), pos.pieces());
            kingAttack = givesCheck || (att & rootKingZone);
        }

        // Pruning at shallow depth
        if (!rootNode && pos.non_pawn_material(us) && bestValue > VALUE_TB_LOSS_IN_MAX_PLY) {
            if (!paranoidOpp) moveCountPruning = moveCount >= futility_move_count(improving, depth);
            int lmrDepth = std::max(newDepth - reduction(improving, depth, moveCount), 0);
            if (capture || givesCheck) {
                if (!pos.see_ge(move, -200 * depth)) continue;
            } else if (!paranoidOpp) {
                if (!ss->inCheck && lmrDepth < 7 && ss->staticEval + 120 + 140 * lmrDepth <= alpha) continue;
                if (!pos.see_ge(move, -25 * lmrDepth * lmrDepth)) continue;
            }
        }

        // Extensions
        if (ss->ply < rootDepth * 2) {
            if (!rootNode && depth >= 7 && move == ttMove && !excludedMove && std::abs(ttValue) < VALUE_KNOWN_WIN &&
                (tte.bound & BOUND_LOWER) && tte.depth >= depth - 3) {
                // Singular extension: is the TT move the only good move here?
                Value singularBeta = ttValue - 2 * depth;
                int singularDepth = (depth - 1) / 2;
                ss->excludedMove = move;
                Value v = search<NonPV>(pos, ss, singularBeta - 1, singularBeta, singularDepth, cutNode);
                ss->excludedMove = MOVE_NONE;
                if (v < singularBeta) {
                    extension = 1;
                    if (!PvNode && v < singularBeta - 25 && ss->doubleExtensions <= 6) extension = 2;
                } else if (singularBeta >= beta)
                    return singularBeta;  // multi-cut
                else if (ttValue >= beta)
                    extension = -1;
            } else if (givesCheck && pos.see_ge(move, 0))
                extension = 1;
        }
        newDepth += extension;
        ss->doubleExtensions = (rootNode ? 0 : (ss - 1)->doubleExtensions) + (extension == 2);

        // Reduction for late moves, computed before the move is made
        int r = 0;
        bool doLmr = depth >= 2 && moveCount > 1 + rootNode && (!capture || !pos.see_ge(move, 0));
        if (doLmr) {
            r = reduction(improving, depth, moveCount);
            if (ss->ttPv) r -= 1;
            if (PvNode) r -= 1;
            if (cutNode) r += 1;
            if (ttCapture && !capture) r += 1;
            if (move == ss->killers[0] || move == ss->killers[1] || move == countermove) r -= 1;
            if (!capture) {
                int statScore = 2 * mainHistory[us][from_to(move)] + (*contHist[0])[movedPiece][to_sq(move)] +
                                (*contHist[1])[movedPiece][to_sq(move)] - 4000;
                r -= statScore / 10000;
            }
            if (kingAttack) r -= 2;  // paranoid: look harder at attacks on our king
        }

        ss->currentMove = move;
        ss->continuationHistory = &continuationHistory[movedPiece][to_sq(move)];
        pos.do_move(move, givesCheck);

        Value value = -VALUE_INFINITE;
        if (doLmr) {
            int d = std::clamp(newDepth - r, 1, newDepth + 1);
            value = -search<NonPV>(pos, ss + 1, -(alpha + 1), -alpha, d, true);
            if (value > alpha && d < newDepth)
                value = -search<NonPV>(pos, ss + 1, -(alpha + 1), -alpha, newDepth, !cutNode);
        } else if (!PvNode || moveCount > 1)
            value = -search<NonPV>(pos, ss + 1, -(alpha + 1), -alpha, newDepth, !cutNode);

        if (PvNode && (moveCount == 1 || (value > alpha && (rootNode || value < beta)))) {
            (ss + 1)->pv = pv;
            (ss + 1)->pv[0] = MOVE_NONE;
            value = -search<PV>(pos, ss + 1, -beta, -alpha, newDepth, false);
        }

        pos.undo_move(move);

        if (Threads.stop.load(std::memory_order_relaxed)) return VALUE_ZERO;

        if (rootNode) {
            RootMove& rm = *std::find(rootMoves.begin(), rootMoves.end(), move);
            rm.averageScore = rm.averageScore != -VALUE_INFINITE ? (2 * value + rm.averageScore) / 3 : value;
            if (moveCount == 1 || value > alpha) {
                rm.score = value;
                rm.selDepth = selDepth;
                rm.pv.resize(1);
                for (Move* m = (ss + 1)->pv; m && *m != MOVE_NONE; ++m) rm.pv.push_back(*m);
                if (moveCount > 1 && idx == 0) bestMoveChanges += 1;
            } else
                rm.score = -VALUE_INFINITE;
        }

        if (value > bestValue) {
            bestValue = value;
            if (value > alpha) {
                bestMove = move;
                if (PvNode && !rootNode) update_pv(ss->pv, move, (ss + 1)->pv);
                if (value >= beta) break;
                alpha = value;
            }
        }

        if (move != bestMove) {
            if (capture && captureCount < 32) capturesSearched[captureCount++] = move;
            else if (!capture && quietCount < 64) quietsSearched[quietCount++] = move;
        }
    }

    if (!moveCount)
        bestValue = excludedMove ? alpha : ss->inCheck ? mated_in(ss->ply) : draw_value(pos);
    else if (bestMove)
        update_all_stats(pos, ss, bestMove, prevSq, quietsSearched, quietCount, capturesSearched, captureCount, depth);

    if (PvNode) bestValue = std::min(bestValue, maxValue);

    if (!excludedMove && !(rootNode && pvIdx))
        TT.store(posKey, value_to_tt(bestValue, ss->ply), ss->ttPv,
                 bestValue >= beta    ? BOUND_LOWER
                 : PvNode && bestMove ? BOUND_EXACT
                                      : BOUND_UPPER,
                 depth, bestMove, ss->staticEval);
    return bestValue;
}

// ---------------------------------------------------------------------------
// Quiescence search
// ---------------------------------------------------------------------------
template<NodeType NT>
Value SearchThread::qsearch(Position& pos, Stack* ss, Value alpha, Value beta, int depth) {
    constexpr bool PvNode = NT == PV;
    Move pv[MAX_PLY + 1];
    if (PvNode) {
        (ss + 1)->pv = pv;
        ss->pv[0] = MOVE_NONE;
    }

    add_node();
    if (PvNode && selDepth < ss->ply + 1) selDepth = ss->ply + 1;
    ss->inCheck = pos.checkers();
    Move bestMove = MOVE_NONE;

    if (pos.is_draw(ss->ply) || ss->ply >= MAX_PLY - 1)
        return (ss->ply >= MAX_PLY - 1 && !ss->inCheck) ? evaluator.evaluate(pos) : draw_value(pos);
    if (pos.is_insufficient_material()) return draw_value(pos);

    const int ttDepth = ss->inCheck || depth >= DEPTH_QS ? DEPTH_QS : DEPTH_QS_NO_CHECKS;
    const Key posKey = pos.key() ^ rootSalt;
    TTData tte{};
    const bool ttHit = TT.probe(posKey, tte);
    const Value ttValue = ttHit ? value_from_tt(tte.value, ss->ply, pos.rule50_count()) : VALUE_NONE;
    const Move ttMove = ttHit ? tte.move : MOVE_NONE;
    const bool pvHit = ttHit && tte.pv;

    if (!PvNode && ttHit && tte.depth >= ttDepth && ttValue != VALUE_NONE &&
        (tte.bound & (ttValue >= beta ? BOUND_LOWER : BOUND_UPPER)))
        return ttValue;

    Value bestValue, futilityBase;
    if (ss->inCheck) {
        ss->staticEval = VALUE_NONE;
        bestValue = futilityBase = -VALUE_INFINITE;
    } else {
        if (ttHit) {
            ss->staticEval = bestValue = tte.eval != VALUE_NONE ? tte.eval : evaluator.evaluate(pos);
            if (ttValue != VALUE_NONE && (tte.bound & (ttValue > bestValue ? BOUND_LOWER : BOUND_UPPER)))
                bestValue = ttValue;
        } else
            ss->staticEval = bestValue = evaluator.evaluate(pos);

        if (bestValue >= beta) {  // stand pat
            if (!ttHit)
                TT.store(posKey, value_to_tt(bestValue, ss->ply), false, BOUND_LOWER, DEPTH_NONE, MOVE_NONE,
                         ss->staticEval);
            return bestValue;
        }
        if (PvNode && bestValue > alpha) alpha = bestValue;
        futilityBase = bestValue + 155;
    }

    const PieceToHistory* contHist[] = {(ss - 1)->continuationHistory, (ss - 2)->continuationHistory};
    const bool genChecks = SearchCfg.use_qsearch_checks() && depth >= DEPTH_QS && !ss->inCheck;
    MovePicker mp(pos, ttMove, &mainHistory, &captureHistory, contHist, genChecks);

    Move move;
    while ((move = mp.next_move()) != MOVE_NONE) {
        if (!pos.legal(move)) continue;
        const bool givesCheck = pos.gives_check(move);

        if (bestValue > VALUE_TB_LOSS_IN_MAX_PLY) {
            if (!givesCheck && futilityBase > -VALUE_KNOWN_WIN && type_of(move) != PROMOTION) {
                Value futilityValue = futilityBase + PieceValue[pos.piece_on(to_sq(move))];
                if (futilityValue <= alpha) {
                    bestValue = std::max(bestValue, futilityValue);
                    continue;
                }
                if (futilityBase <= alpha && !pos.see_ge(move, 1)) {
                    bestValue = std::max(bestValue, futilityBase);
                    continue;
                }
            }
            if (!pos.see_ge(move, 0)) continue;
        }

        ss->currentMove = move;
        ss->continuationHistory = &continuationHistory[pos.moved_piece(move)][to_sq(move)];
        pos.do_move(move, givesCheck);
        Value value = -qsearch<NT>(pos, ss + 1, -beta, -alpha, depth - 1);
        pos.undo_move(move);

        if (value > bestValue) {
            bestValue = value;
            if (value > alpha) {
                bestMove = move;
                if (PvNode) update_pv(ss->pv, move, (ss + 1)->pv);
                if (value < beta) alpha = value;
                else break;
            }
        }
    }

    if (ss->inCheck && bestValue == -VALUE_INFINITE) return mated_in(ss->ply);

    TT.store(posKey, value_to_tt(bestValue, ss->ply), pvHit, bestValue >= beta ? BOUND_LOWER : BOUND_UPPER, ttDepth,
             bestMove, ss->staticEval);
    return bestValue;
}

}  // namespace teko
