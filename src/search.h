// TekoEngine - search.h: iterative deepening alpha-beta search with Lazy SMP.
#pragma once

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "eval.h"
#include "misc.h"
#include "movepick.h"
#include "position.h"
#include "timeman.h"
#include "tt.h"

namespace teko {

struct SearchLimits {
    TimePoint time[COLOR_NB] = {0, 0};
    TimePoint inc[COLOR_NB] = {0, 0};
    int movestogo = 0;
    int depth = 0;
    int mate = 0;
    TimePoint movetime = 0;
    uint64_t nodes = 0;
    bool infinite = false;
    bool ponder = false;
    std::vector<Move> searchmoves;
    TimePoint startTime = 0;

    bool use_time_management() const { return time[WHITE] || time[BLACK]; }
};

struct RootMove {
    explicit RootMove(Move m) : pv(1, m) {}
    bool operator==(Move m) const { return pv[0] == m; }
    // Sorted by descending score, then previous score
    bool operator<(const RootMove& m) const {
        return m.score != score ? m.score < score : m.previousScore < previousScore;
    }

    Value score = -VALUE_INFINITE;
    Value previousScore = -VALUE_INFINITE;
    Value averageScore = -VALUE_INFINITE;
    int selDepth = 0;
    bool tbRanked = false;
    int tbRank = 0;
    std::vector<Move> pv;
};

// Search stack entry, one per ply.
struct Stack {
    Move* pv;
    PieceToHistory* continuationHistory;
    int ply;
    Move currentMove;
    Move excludedMove;
    Move killers[2];
    Value staticEval;
    int moveCount;
    int doubleExtensions;
    bool inCheck;
    bool ttPv;
};

enum NodeType { NonPV, PV, Root };

class SearchThread {
  public:
    explicit SearchThread(size_t index);
    ~SearchThread();
    SearchThread(const SearchThread&) = delete;
    SearchThread& operator=(const SearchThread&) = delete;

    void start_searching();
    void wait_for_search_finished();
    void clear();  // forget histories (new game)

    size_t idx;
    Position rootPos;
    std::vector<RootMove> rootMoves;
    Eval::Evaluator evaluator;

    ButterflyHistory mainHistory;
    CaptureHistory captureHistory;
    ContinuationHistory continuationHistory;
    CounterMoveTable counterMoves;

    std::atomic<uint64_t> nodes{0};
    std::atomic<uint64_t> tbHits{0};
    int selDepth = 0;
    int rootDepth = 0;
    int completedDepth = 0;
    int nmpMinPly = 0;
    size_t pvIdx = 0;
    Color rootColor = WHITE;
    Key rootSalt = 0;

    // Main thread only
    TimeManager tm;
    double bestMoveChanges = 0;
    Value previousIterationScore = VALUE_NONE;
    Move lastBestMove = MOVE_NONE;
    int lastBestMoveDepth = 0;
    int callsCnt = 0;

  private:
    friend class ThreadPool;
    void idle_loop();
    void search();
    void main_search();
    void check_time();
    template<NodeType NT>
    Value search(Position& pos, Stack* ss, Value alpha, Value beta, int depth, bool cutNode);
    template<NodeType NT>
    Value qsearch(Position& pos, Stack* ss, Value alpha, Value beta, int depth);
    Value draw_value(const Position& pos) const {
        return evaluator.draw_value(pos.side_to_move()) + 1 - int(nodes.load(std::memory_order_relaxed) & 2);
    }
    void add_node() { nodes.store(nodes.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed); }
    void update_all_stats(const Position& pos, Stack* ss, Move bestMove, Square prevSq, Move* quiets,
                          int quietCount, Move* captures, int captureCount, int depth);
    void update_quiet_stats(const Position& pos, Stack* ss, Move move, int bonus);

    std::mutex mutex;
    std::condition_variable cv;
    bool exit = false;
    bool searching = true;
    std::thread stdThread;
};

// Information about a finished search, for callers that need the result
// directly (bench, data generation, tests).
struct SearchResult {
    Move bestMove = MOVE_NONE;
    Move ponderMove = MOVE_NONE;
    Value score = VALUE_NONE;
    int depth = 0;
    uint64_t nodes = 0;
    std::vector<Move> pv;
};

class ThreadPool {
  public:
    ~ThreadPool();
    void set(size_t n);
    void clear();
    // Starts a search in the background. When `silent` is set no UCI output
    // is printed (the result is still available via last_result()).
    void start_thinking(const Position& pos, const SearchLimits& limits, bool silent = false);
    void wait_for_search_finished();
    void ponderhit();
    uint64_t nodes_searched() const;
    uint64_t tb_hits() const;
    SearchThread* main() const { return threads.front(); }
    size_t size() const { return threads.size(); }
    const SearchResult& last_result() const { return result; }

    std::atomic<bool> stop{false};
    std::atomic<bool> ponder{false};
    SearchLimits limits;
    bool silent = false;
    int moveOverhead = 50;

    // Opening book and tablebases
    bool useBook = true;
    int tbProbeDepth = 1;
    int tbProbeLimit = 7;
    bool tbUseRule50 = true;
    int tbCardinality = 0;  // for the current search
    bool rootInTB = false;
    std::vector<SearchThread*> threads;
    SearchResult result;
};

extern ThreadPool Threads;

namespace Search {
void init();
// Runs a search to completion on the calling thread pool and returns the result.
SearchResult run(const Position& pos, const SearchLimits& limits);
// UCI score string ("cp 25" / "mate 3")
std::string score_to_uci(Value v);
}  // namespace Search

}  // namespace teko
