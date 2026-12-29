// TekoEngine Texel tuner.
//
// Fits all evaluation weights (params.h) to game results and search scores
// with mini-batch gradient descent (Adam). Each position is traced once
// (Eval::evaluate_trace) into a sparse list of feature coefficients; the
// tuner then rebuilds the evaluation exactly, including the non-linear king
// danger formula, the endgame scale factor and the 50-move damping.
//
// Usage:
//   teko-tune data1.txt [data2.txt ...] [--epochs 40] [--lr 1.0] [--batch 32768]
//             [--result-weight 0.5] [--max 2000000] [--threads 4] [--out src/params_values.inc]
// Data lines: "<fen> | <result 1.0/0.5/0.0 white's view> | <score cp white's view> [| <label score>]"
// When a fourth field is present (e.g. a Stockfish score) it is used as the
// score label instead of the third.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "engine.h"
#include "eval.h"
#include "params.h"
#include "position.h"

using namespace teko;

namespace {

struct Coef {
    uint16_t idx;
    int8_t w;
    int8_t b;
};

struct Entry {
    uint32_t start;
    uint16_t count;
    uint8_t phase;
    uint8_t scale;
    uint8_t rule50;
    uint8_t ksActive;
    float result;
    float scoreLabel;  // centipawns, white's view
    float target;
};

std::vector<Coef> Coefs;
std::vector<Entry> Entries;
bool IsKS[NUM_PARAMS];
double P[NUM_PARAMS][2];

constexpr double LN10 = 2.302585092994046;

double sigmoid(double v, double K) { return 1.0 / (1.0 + std::exp(-K * v * LN10 / 400.0)); }

struct EvalParts {
    double v, dmg, deg;
    double umg[2], ueg[2];
};

inline EvalParts eval_entry(const Entry& e) {
    EvalParts r{};
    double mgLin = 0, egLin = 0;
    for (uint32_t k = e.start; k < e.start + e.count; ++k) {
        const Coef& c = Coefs[k];
        if (IsKS[c.idx]) {
            r.umg[0] += c.w * P[c.idx][0];
            r.ueg[0] += c.w * P[c.idx][1];
            r.umg[1] += c.b * P[c.idx][0];
            r.ueg[1] += c.b * P[c.idx][1];
        } else {
            int d = c.w - c.b;
            mgLin += d * P[c.idx][0];
            egLin += d * P[c.idx][1];
        }
    }
    double mg = mgLin, eg = egLin;
    for (int c = 0; c < 2; ++c) {
        if (!(e.ksActive & (1 << c))) continue;
        double sign = c == 0 ? -1.0 : 1.0;
        double pm = std::clamp(r.umg[c], 0.0, 2000.0), pe = std::clamp(r.ueg[c], 0.0, 2000.0);
        mg += sign * pm * pm / 720.0;
        eg += sign * pe / 20.0;
    }
    double damp = (200.0 - std::min<int>(e.rule50, 100)) / 200.0;
    r.dmg = e.phase / 24.0 * damp;
    r.deg = (24.0 - e.phase) * e.scale / 64.0 / 24.0 * damp;
    r.v = mg * r.dmg + eg * r.deg;
    return r;
}

double total_loss(double K, size_t begin, size_t end, bool useTarget, int threads) {
    std::vector<double> partial(threads, 0.0);
    std::vector<std::thread> ts;
    size_t n = end - begin;
    for (int t = 0; t < threads; ++t)
        ts.emplace_back([&, t] {
            size_t a = begin + n * t / threads, b = begin + n * (t + 1) / threads;
            double s = 0;
            for (size_t i = a; i < b; ++i) {
                const Entry& e = Entries[i];
                double target = useTarget ? e.target : e.result;
                double d = sigmoid(eval_entry(e).v, K) - target;
                s += d * d;
            }
            partial[t] = s;
        });
    for (auto& t : ts) t.join();
    double s = 0;
    for (double x : partial) s += x;
    return s / double(std::max<size_t>(1, n));
}

void load(const std::string& path, size_t maxEntries) {
    std::ifstream in(path);
    if (!in) {
        std::cerr << "cannot open " << path << "\n";
        return;
    }
    std::string line;
    Eval::Trace tr;
    size_t skipped = 0, before = Entries.size();
    while (std::getline(in, line) && Entries.size() < maxEntries) {
        size_t p1 = line.find('|');
        if (p1 == std::string::npos) continue;
        size_t p2 = line.find('|', p1 + 1);
        size_t p3 = p2 == std::string::npos ? std::string::npos : line.find('|', p2 + 1);
        std::string fen = line.substr(0, p1);
        double result = std::stod(line.substr(p1 + 1, p2 - p1 - 1));
        double score = p2 == std::string::npos ? 0.0 : std::stod(line.substr(p2 + 1, p3 == std::string::npos ? std::string::npos : p3 - p2 - 1));
        if (p3 != std::string::npos) score = std::stod(line.substr(p3 + 1));

        Position pos;
        if (!pos.set(fen) || pos.checkers()) {
            ++skipped;
            continue;
        }
        Eval::evaluate_trace(pos, tr);
        if (tr.special) {
            ++skipped;
            continue;
        }
        Entry e{};
        e.start = uint32_t(Coefs.size());
        for (int i = 0; i < NUM_PARAMS; ++i)
            if (tr.coef[i][WHITE] || tr.coef[i][BLACK])
                Coefs.push_back({uint16_t(i), int8_t(tr.coef[i][WHITE]), int8_t(tr.coef[i][BLACK])});
        e.count = uint16_t(Coefs.size() - e.start);
        e.phase = uint8_t(tr.phase);
        e.scale = uint8_t(tr.scale);
        e.rule50 = uint8_t(std::min(tr.rule50, 100));
        e.ksActive = uint8_t((tr.ksActive[WHITE] ? 1 : 0) | (tr.ksActive[BLACK] ? 2 : 0));
        e.result = float(result);
        e.scoreLabel = float(score);
        Entries.push_back(e);
    }
    std::cout << path << ": " << Entries.size() - before << " positions (" << skipped << " skipped)\n";
}

void write_params(const std::string& path) {
    std::ofstream out(path);
    out << "// TekoEngine evaluation weights (mg, eg) in the order of TEKO_EVAL_PARAMS.\n"
        << "// Initial material/PSQT values: PeSTO (Ronald Friederich, Chess Programming Wiki).\n"
        << "// This file is rewritten by tools/tune (teko-tune).\n"
        << "//\n"
        << "// Copyright (C) 2026 sigmamarko\n"
        << "// SPDX-License-Identifier: GPL-3.0-or-later\n";
    for (int t = 0; t < ParamTableSize; ++t) {
        const ParamInfo& pi = ParamTable[t];
        out << "// " << pi.name << "\n";
        int perLine = pi.size == 6 ? 6 : pi.size == 9 ? 9 : 8;
        for (int i = 0; i < pi.size; ++i) {
            if (i % perLine == 0) out << "   ";
            Score s = Params[pi.start + i];
            out << " S(" << mg_value(s) << ", " << eg_value(s) << "),";
            if (i % perLine == perLine - 1 || i == pi.size - 1) out << "\n";
        }
    }
}

void store_params() {
    for (int i = 0; i < NUM_PARAMS; ++i)
        Params[i] = make_score(int(std::lround(P[i][0])), int(std::lround(P[i][1])));
    Params[P_PieceValue + KING - 1] = SCORE_ZERO;
}

}  // namespace

int main(int argc, char* argv[]) {
    std::vector<std::string> files;
    int epochs = 40, batch = 32768, threads = int(std::max(1u, std::thread::hardware_concurrency()));
    double lr = 1.0, resultWeight = 0.5;
    size_t maxEntries = 3000000;
    std::string out = "params_values.inc";
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next = [&] { return std::string(argv[++i]); };
        if (a == "--epochs") epochs = std::stoi(next());
        else if (a == "--lr") lr = std::stod(next());
        else if (a == "--batch") batch = std::stoi(next());
        else if (a == "--result-weight") resultWeight = std::stod(next());
        else if (a == "--max") maxEntries = std::stoull(next());
        else if (a == "--threads") threads = std::stoi(next());
        else if (a == "--out") out = next();
        else files.push_back(a);
    }
    if (files.empty()) {
        std::cerr << "usage: teko-tune <data files> [options]\n";
        return 1;
    }

    init_engine();
    for (int t = 0; t < ParamTableSize; ++t)
        for (int i = 0; i < ParamTable[t].size; ++i) IsKS[ParamTable[t].start + i] = ParamTable[t].group == 1;
    for (int i = 0; i < NUM_PARAMS; ++i) {
        P[i][0] = mg_value(Params[i]);
        P[i][1] = eg_value(Params[i]);
    }

    for (const auto& f : files) load(f, maxEntries);
    if (Entries.size() < 1000) {
        std::cerr << "not enough data\n";
        return 1;
    }

    // Sanity check: the rebuilt evaluation must match the engine's traced one.
    {
        double maxDiff = 0;
        std::ifstream in(files[0]);
        std::string line;
        Eval::Trace tr;
        size_t k = 0;
        for (size_t i = 0; i < Entries.size() && k < 2000; ++i) {
            // Entries keep their file order: re-trace the first positions of the first file.
            if (!std::getline(in, line)) break;
            Position pos;
            if (!pos.set(line.substr(0, line.find('|'))) || pos.checkers()) continue;
            Value v = Eval::evaluate_trace(pos, tr);
            if (tr.special) continue;
            maxDiff = std::max(maxDiff, std::abs(eval_entry(Entries[k]).v - double(v)));
            ++k;
        }
        std::cout << "reconstruction check on " << k << " positions: max |diff| = " << maxDiff << " cp\n";
        if (maxDiff > 3.0) std::cout << "WARNING: tuner evaluation differs from the engine's\n";
    }

    // Shuffle and hold out 5% for validation
    std::mt19937_64 rng(12345);
    std::shuffle(Entries.begin(), Entries.end(), rng);
    size_t nValid = Entries.size() / 20, nTrain = Entries.size() - nValid;

    // Fit the sigmoid scale K to the game results with the starting weights
    double lo = 0.3, hi = 3.0;
    for (int it = 0; it < 40; ++it) {
        double m1 = lo + (hi - lo) / 3, m2 = hi - (hi - lo) / 3;
        if (total_loss(m1, 0, nTrain, false, threads) < total_loss(m2, 0, nTrain, false, threads)) hi = m2;
        else lo = m1;
    }
    double K = (lo + hi) / 2;

    // The score labels (e.g. Stockfish centipawns) have their own scale: fit
    // a separate K so that both are converted to win probabilities.
    auto labelLoss = [&](double k) {
        double s = 0;
        for (size_t i = 0; i < nTrain; ++i) {
            double d = sigmoid(Entries[i].scoreLabel, k) - Entries[i].result;
            s += d * d;
        }
        return s;
    };
    lo = 0.1, hi = 5.0;
    for (int it = 0; it < 50; ++it) {
        double m1 = lo + (hi - lo) / 3, m2 = hi - (hi - lo) / 3;
        if (labelLoss(m1) < labelLoss(m2)) hi = m2;
        else lo = m1;
    }
    double KLabel = (lo + hi) / 2;
    for (auto& e : Entries)
        e.target = float(resultWeight * e.result + (1 - resultWeight) * sigmoid(e.scoreLabel, KLabel));
    std::cout << std::fixed << std::setprecision(6) << "K = " << K << ", K(label) = " << KLabel << ", train " << nTrain
              << ", valid " << nValid
              << "\ninitial loss: train " << total_loss(K, 0, nTrain, true, threads) << "  valid "
              << total_loss(K, nTrain, Entries.size(), true, threads) << "  (results only "
              << total_loss(K, nTrain, Entries.size(), false, threads) << ")\n";

    // Adam
    std::vector<double> m(NUM_PARAMS * 2, 0.0), v(NUM_PARAMS * 2, 0.0);
    const double b1 = 0.9, b2 = 0.999, eps = 1e-8;
    long step = 0;
    for (int ep = 0; ep < epochs; ++ep) {
        std::shuffle(Entries.begin(), Entries.begin() + long(nTrain), rng);
        double epochLr = lr * (ep < epochs * 3 / 4 ? 1.0 : 0.3);
        for (size_t bstart = 0; bstart < nTrain; bstart += size_t(batch)) {
            size_t bend = std::min(nTrain, bstart + size_t(batch));
            std::vector<std::vector<double>> grads(threads, std::vector<double>(NUM_PARAMS * 2, 0.0));
            std::vector<std::thread> ts;
            size_t n = bend - bstart;
            for (int t = 0; t < threads; ++t)
                ts.emplace_back([&, t] {
                    auto& g = grads[t];
                    size_t a = bstart + n * t / threads, b = bstart + n * (t + 1) / threads;
                    for (size_t i = a; i < b; ++i) {
                        const Entry& e = Entries[i];
                        EvalParts ev = eval_entry(e);
                        double s = sigmoid(ev.v, K);
                        double dv = (s - e.target) * s * (1 - s) * K * LN10 / 400.0;
                        for (uint32_t k = e.start; k < e.start + e.count; ++k) {
                            const Coef& c = Coefs[k];
                            if (!IsKS[c.idx]) {
                                int d = c.w - c.b;
                                g[c.idx * 2] += dv * d * ev.dmg;
                                g[c.idx * 2 + 1] += dv * d * ev.deg;
                                continue;
                            }
                            for (int col = 0; col < 2; ++col) {
                                if (!(e.ksActive & (1 << col))) continue;
                                int coef = col == 0 ? c.w : c.b;
                                if (!coef) continue;
                                double sign = col == 0 ? -1.0 : 1.0;
                                if (ev.umg[col] > 0 && ev.umg[col] < 2000)
                                    g[c.idx * 2] += dv * sign * (2.0 * ev.umg[col] / 720.0) * coef * ev.dmg;
                                if (ev.ueg[col] > 0 && ev.ueg[col] < 2000)
                                    g[c.idx * 2 + 1] += dv * sign * (1.0 / 20.0) * coef * ev.deg;
                            }
                        }
                    }
                });
            for (auto& t : ts) t.join();
            ++step;
            for (int i = 0; i < NUM_PARAMS * 2; ++i) {
                double gi = 0;
                for (int t = 0; t < threads; ++t) gi += grads[t][i];
                gi /= double(n);
                m[i] = b1 * m[i] + (1 - b1) * gi;
                v[i] = b2 * v[i] + (1 - b2) * gi * gi;
                double mh = m[i] / (1 - std::pow(b1, step)), vh = v[i] / (1 - std::pow(b2, step));
                P[i / 2][i % 2] -= epochLr * mh / (std::sqrt(vh) + eps);
            }
            P[P_PieceValue + KING - 1][0] = P[P_PieceValue + KING - 1][1] = 0;
        }
        std::cout << "epoch " << ep + 1 << "/" << epochs << "  train " << total_loss(K, 0, nTrain, true, threads)
                  << "  valid " << total_loss(K, nTrain, Entries.size(), true, threads) << std::endl;
        store_params();
        write_params(out);
    }
    std::cout << "final loss vs results only (valid): " << total_loss(K, nTrain, Entries.size(), false, threads)
              << "\nwrote " << out << "\n";
    return 0;
}
