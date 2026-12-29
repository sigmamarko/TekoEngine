// TekoEngine - uci.cpp: UCI protocol, options and debugging commands.
//
// Copyright (C) 2026 sigmamarko
// Parts based on Stockfish, Copyright (C) 2004-2021 The Stockfish developers
// (see THIRD_PARTY.md)
// SPDX-License-Identifier: GPL-3.0-or-later

#include "uci.h"

#include <algorithm>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "book.h"
#include "defense.h"
#include "eval.h"
#include "misc.h"
#include "movegen.h"
#include "position.h"
#include "search.h"
#include "tb.h"
#include "tt.h"

namespace teko {

void datagen(std::istringstream& is);  // datagen.cpp

namespace {

const char* StartFEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

// ---------------------------------------------------------------------------
// Options
// ---------------------------------------------------------------------------
struct Option {
    std::string name, type, defaultValue, value;
    int min = 0, max = 0;
    std::function<void(const Option&)> onChange;

    int as_int() const { return std::stoi(value); }
    bool as_bool() const { return value == "true"; }
};

std::vector<Option> Options;

// Playing strength: the Skill option, or UCI_LimitStrength with UCI_Elo
int StrengthSkill = 100, TargetElo = Search::MaxElo;
bool LimitStrength = false;
void apply_strength() { Threads.skill = LimitStrength ? Search::skill_for_elo(TargetElo) : StrengthSkill; }

Option* find_option(const std::string& name) {
    for (auto& o : Options)
        if (to_lower(o.name) == to_lower(name)) return &o;
    return nullptr;
}

void add_spin(const std::string& name, int def, int mn, int mx, std::function<void(const Option&)> f) {
    Options.push_back({name, "spin", std::to_string(def), std::to_string(def), mn, mx, std::move(f)});
}
void add_check(const std::string& name, bool def, std::function<void(const Option&)> f) {
    std::string v = def ? "true" : "false";
    Options.push_back({name, "check", v, v, 0, 0, std::move(f)});
}
void add_string(const std::string& name, const std::string& def, std::function<void(const Option&)> f) {
    Options.push_back({name, "string", def, def, 0, 0, std::move(f)});
}
void add_button(const std::string& name, std::function<void(const Option&)> f) {
    Options.push_back({name, "button", "", "", 0, 0, std::move(f)});
}

void init_options() {
    if (!Options.empty()) return;
    const DefenseConfig def;
    add_spin("Hash", 64, 1, 65536, [](const Option& o) { TT.resize(size_t(o.as_int())); });
    add_spin("Threads", 1, 1, 256, [](const Option& o) { Threads.set(size_t(o.as_int())); });
    add_spin("MoveOverhead", 50, 0, 5000, [](const Option& o) { Threads.moveOverhead = o.as_int(); });
    add_button("Clear Hash", [](const Option&) { TT.clear(); });
    add_check("Ponder", false, [](const Option&) {});
    add_spin("MultiPV", 1, 1, 256, [](const Option& o) { Threads.multiPV = size_t(o.as_int()); });

    // Playing strength: Skill 0-100 (100 = full strength), or a target Elo
    add_spin("Skill", 100, 0, 100, [](const Option& o) { StrengthSkill = o.as_int(); apply_strength(); });
    add_check("UCI_LimitStrength", false, [](const Option& o) { LimitStrength = o.as_bool(); apply_strength(); });
    add_spin("UCI_Elo", Search::MaxElo, Search::MinElo, Search::MaxElo, [](const Option& o) {
        TargetElo = o.as_int();
        apply_strength();
    });
    add_check("OwnBook", true, [](const Option& o) { Threads.useBook = o.as_bool(); });
    add_string("BookFile", "", [](const Option& o) {
        if (o.value.empty()) Book::load_builtin();
        else if (!Book::load_file(o.value)) sync_println("info string could not load book " + o.value);
    });
    add_string("SyzygyPath", "", [](const Option& o) { Tablebases::init(o.value); });
    add_spin("SyzygyProbeDepth", 1, 1, 100, [](const Option& o) { Threads.tbProbeDepth = o.as_int(); });
    add_check("Syzygy50MoveRule", true, [](const Option& o) { Threads.tbUseRule50 = o.as_bool(); });
    add_spin("SyzygyProbeLimit", 7, 0, 7, [](const Option& o) { Threads.tbProbeLimit = o.as_int(); });

    // Defensive layer
    add_check("DefensiveMode", def.enabled, [](const Option& o) { Defense.enabled = o.as_bool(); });
    add_spin("DrawValue", def.drawValue, -300, 300, [](const Option& o) { Defense.drawValue = o.as_int(); });
    add_spin("DrawPull", def.drawPull, 0, 100, [](const Option& o) { Defense.drawPull = o.as_int(); });
    add_spin("OwnKingSafety", def.ownKingSafety, 50, 300, [](const Option& o) { Defense.ownKingSafety = o.as_int(); });
    add_spin("OppThreats", def.oppThreats, 50, 300, [](const Option& o) { Defense.oppThreats = o.as_int(); });
    add_spin("OppPassers", def.oppPassers, 50, 300, [](const Option& o) { Defense.oppPassers = o.as_int(); });
    add_spin("OppMobility", def.oppMobility, 50, 300, [](const Option& o) { Defense.oppMobility = o.as_int(); });
    add_check("ParanoidSearch", def.paranoid, [](const Option& o) { Defense.paranoid = o.as_bool(); });
    add_check("MateThreatExtension", def.mateThreatExt, [](const Option& o) { Defense.mateThreatExt = o.as_bool(); });
    add_check("QSearchChecks", def.qsearchChecks, [](const Option& o) { Defense.qsearchChecks = o.as_bool(); });
    add_check("PanicTime", def.panicTime, [](const Option& o) { Defense.panicTime = o.as_bool(); });
}

void print_options() {
    for (const auto& o : Options) {
        std::string line = "option name " + o.name + " type " + o.type;
        if (o.type == "spin")
            line += " default " + o.defaultValue + " min " + std::to_string(o.min) + " max " + std::to_string(o.max);
        else if (o.type == "check")
            line += " default " + o.defaultValue;
        else if (o.type == "string")
            line += " default " + (o.defaultValue.empty() ? std::string("<empty>") : o.defaultValue);
        sync_println(line);
    }
}

void cmd_setoption(std::istringstream& is) {
    Threads.wait_for_search_finished();
    std::string token, name, value;
    is >> token;  // "name"
    while (is >> token && token != "value") name += (name.empty() ? "" : " ") + token;
    while (is >> token) value += (value.empty() ? "" : " ") + token;

    Option* o = find_option(name);
    if (!o) {
        sync_println("info string unknown option " + name);
        return;
    }
    if (o->type == "spin") {
        try {
            int v = std::clamp(std::stoi(value), o->min, o->max);
            o->value = std::to_string(v);
        } catch (...) {
            sync_println("info string invalid value for " + o->name);
            return;
        }
    } else if (o->type == "check") {
        std::string v = to_lower(value);
        if (v != "true" && v != "false") return;
        o->value = v;
    } else if (o->type == "string")
        o->value = value == "<empty>" ? "" : value;
    if (o->onChange) o->onChange(*o);
}

// ---------------------------------------------------------------------------
// Commands
// ---------------------------------------------------------------------------
void cmd_position(Position& pos, std::istringstream& is) {
    std::string token, fen;
    is >> token;
    if (token == "startpos") {
        fen = StartFEN;
        is >> token;  // "moves"
    } else if (token == "fen") {
        while (is >> token && token != "moves") fen += token + " ";
    } else
        return;
    if (!pos.set(fen)) sync_println("info string invalid FEN, using the start position");
    while (is >> token) {
        Move m = uci_to_move(pos, token);
        if (m == MOVE_NONE) {
            sync_println("info string illegal move " + token);
            break;
        }
        pos.do_move(m);
    }
}

SearchLimits parse_limits(const Position& pos, std::istringstream& is) {
    SearchLimits limits;
    limits.startTime = now();
    std::string token;
    while (is >> token) {
        if (token == "searchmoves") {
            while (is >> token) {
                Move m = uci_to_move(pos, token);
                if (m != MOVE_NONE) limits.searchmoves.push_back(m);
            }
        } else if (token == "wtime") is >> limits.time[WHITE];
        else if (token == "btime") is >> limits.time[BLACK];
        else if (token == "winc") is >> limits.inc[WHITE];
        else if (token == "binc") is >> limits.inc[BLACK];
        else if (token == "movestogo") is >> limits.movestogo;
        else if (token == "depth") is >> limits.depth;
        else if (token == "nodes") is >> limits.nodes;
        else if (token == "movetime") is >> limits.movetime;
        else if (token == "mate") is >> limits.mate;
        else if (token == "infinite") limits.infinite = true;
        else if (token == "ponder") limits.ponder = true;
    }
    // Negative clock values can come from some GUIs when flagging
    for (Color c : {WHITE, BLACK}) {
        limits.time[c] = std::max<TimePoint>(limits.time[c], 0);
        limits.inc[c] = std::max<TimePoint>(limits.inc[c], 0);
    }
    return limits;
}

void cmd_perft(Position& pos, int depth) {
    TimePoint start = now();
    uint64_t total = 0;
    for (const auto& em : MoveList<LEGAL>(pos)) {
        uint64_t n = 1;
        if (depth > 1) {
            pos.do_move(em.move);
            n = perft(pos, depth - 1);
            pos.undo_move(em.move);
        }
        total += n;
        sync_println(move_to_uci(em.move) + ": " + std::to_string(n));
    }
    TimePoint elapsed = std::max<TimePoint>(1, now() - start);
    sync_println("\nNodes searched: " + std::to_string(total));
    sync_println("Time (ms): " + std::to_string(elapsed) + "  nps: " + std::to_string(total * 1000 / uint64_t(elapsed)));
}

const char* BenchFens[] = {
    "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 10",
    "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 11",
    "4rrk1/pp1n3p/3q2pQ/2p1pb2/2PP4/2P3N1/P2B2PP/4RRK1 b - - 7 19",
    "rq3rk1/ppp2ppp/1bnpb3/3N2B1/3NP3/7P/PPPQ1PP1/2KR3R w - - 7 14",
    "r1bq1r1k/1pp1n1pp/1p1p4/4p2Q/4Pp2/1BNP4/PPP2PPP/3R1RK1 w - - 2 14",
    "r3r1k1/2p2ppp/p1p1bn2/8/1q2P3/2NPQN2/PPP3PP/R4RK1 b - - 2 15",
    "r1bbk1nr/pp3p1p/2n5/1N4p1/2Np1B2/8/PPP2PPP/2KR1B1R w kq - 0 13",
    "r1bq1rk1/ppp1nppp/4n3/3p3Q/3P4/1BP1B3/PP1N2PP/R4RK1 w - - 1 16",
    "4r1k1/r1q2ppp/ppp2n2/4P3/5Rb1/1N1BQ3/PPP3PP/R5K1 w - - 1 17",
    "2rqkb1r/ppp2p2/2npb1p1/1N1Nn2p/2P1PP2/8/PP2B1PP/R1BQK2R b KQ - 0 11",
    "r1bq1b1r/ppp3kp/2n1Nnp1/3pp3/2B5/4P3/PPPP1PPP/RNBQK2R w KQ - 0 9",
    "8/1p3pp1/7p/5P1P/2k3P1/8/2K2P2/8 w - - 0 1",
    "8/pp2r1k1/2p1p3/3pP2p/1P1P1P1P/P5KR/8/8 w - - 0 1",
    "8/3p4/p1bk3p/Pp6/1Kp1PpPp/2P2P1P/2P5/5B2 b - - 0 1",
    "5k2/7R/4P2p/5K2/p1r2P1p/8/8/8 b - - 0 1",
    "6k1/6p1/P6p/r1N5/5p2/7P/1b3PP1/4R1K1 w - - 0 1",
    "8/8/8/8/5kp1/P7/8/1K1N4 w - - 0 1",
    "8/8/1P6/5pr1/8/4R3/7k/2K5 w - - 0 1",
};

void cmd_bench(int depth) {
    uint64_t totalNodes = 0;
    TimePoint start = now();
    TT.clear();
    Threads.clear();
    for (const char* fen : BenchFens) {
        Position pos;
        pos.set(fen);
        SearchLimits limits;
        limits.depth = depth;
        limits.startTime = now();
        SearchResult r = Search::run(pos, limits);
        totalNodes += r.nodes;
        sync_println(std::string(fen) + "  bestmove " + move_to_uci(r.bestMove) + " " +
                     Search::score_to_uci(r.score));
    }
    TimePoint elapsed = std::max<TimePoint>(1, now() - start);
    sync_println("===========================");
    sync_println("Total time (ms) : " + std::to_string(elapsed));
    sync_println("Nodes searched  : " + std::to_string(totalNodes));
    sync_println("Nodes/second    : " + std::to_string(totalNodes * 1000 / uint64_t(elapsed)));
}

bool handle_command(Position& pos, const std::string& line) {
    std::istringstream is(line);
    std::string token;
    is >> std::skipws >> token;

    if (token == "quit") return false;
    if (token == "uci") {
        sync_println(std::string("id name ") + engine_name() + " " + engine_version());
        sync_println("id author sigmamarko (parts based on Stockfish)");
        print_options();
        sync_println("uciok");
    } else if (token == "isready")
        sync_println("readyok");
    else if (token == "setoption")
        cmd_setoption(is);
    else if (token == "ucinewgame") {
        Threads.wait_for_search_finished();
        TT.clear();
        Threads.clear();
    } else if (token == "position") {
        Threads.wait_for_search_finished();
        cmd_position(pos, is);
    } else if (token == "go") {
        std::istringstream peek(is.str());
        std::string first, second;
        peek >> first >> second;
        if (second == "perft") {
            int depth = 1;
            is >> second >> depth;
            cmd_perft(pos, depth);
        } else
            Threads.start_thinking(pos, parse_limits(pos, is));
    } else if (token == "stop") {
        Threads.ponder = false;
        Threads.stop = true;
    } else if (token == "ponderhit")
        Threads.ponderhit();
    else if (token == "d")
        sync_println(pos.pretty());
    else if (token == "eval") {
        Eval::Evaluator ev;
        ev.configure(pos.side_to_move(), Defense);
        sync_println(Eval::describe(pos, ev));
    } else if (token == "moves") {
        std::string out = "moves";
        for (const auto& em : MoveList<LEGAL>(pos)) out += " " + move_to_uci(em.move);
        sync_println(out);
    } else if (token == "perft") {
        int depth = 1;
        is >> depth;
        cmd_perft(pos, depth);
    } else if (token == "datagen") {
        Threads.wait_for_search_finished();
        datagen(is);
    } else if (token == "bench") {
        int depth = 11;
        is >> depth;
        cmd_bench(depth);
    } else if (!token.empty())
        sync_println("info string unknown command: " + token);
    return true;
}

}  // namespace

void UCI::loop(int argc, char* argv[]) {
    init_options();
    for (const auto& o : Options)
        if (o.name == "Hash" || o.name == "Threads") o.onChange(o);

    Position pos;
    pos.set(StartFEN);

    if (argc > 1) {  // command line mode, e.g. "teko bench"
        std::string cmd;
        for (int i = 1; i < argc; ++i) cmd += std::string(argv[i]) + " ";
        handle_command(pos, cmd);
        Threads.wait_for_search_finished();
        return;
    }

    std::string line;
    while (std::getline(std::cin, line))
        if (!handle_command(pos, trim(line))) break;

    Threads.stop = true;
    Threads.ponder = false;
    Threads.wait_for_search_finished();
}

}  // namespace teko
