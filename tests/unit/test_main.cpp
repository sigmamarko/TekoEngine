// TekoEngine - unit test runner.
//   teko_tests                 run fast and slow tests
//   teko_tests --skip-slow     run fast tests only
//   teko_tests --only-slow     run slow tests only
//   teko_tests <substring>     run tests whose name contains <substring>
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

#include <chrono>
#include <cstring>

#include "engine.h"
#include "test.h"

namespace testing {

std::vector<TestCase>& registry() {
    static std::vector<TestCase> tests;
    return tests;
}

static int g_failures = 0;
static std::string g_current;

void report_failure(const char* file, int line, const std::string& msg) {
    ++g_failures;
    std::cerr << "  FAIL [" << g_current << "] " << file << ":" << line << ": " << msg << "\n";
}

}  // namespace testing

int main(int argc, char* argv[]) {
    bool skipSlow = false, onlySlow = false;
    std::vector<std::string> filters;
    for (int i = 1; i < argc; ++i) {
        if (!std::strcmp(argv[i], "--skip-slow")) skipSlow = true;
        else if (!std::strcmp(argv[i], "--only-slow")) onlySlow = true;
        else filters.push_back(argv[i]);
    }

    teko::init_engine();

    int run = 0, failedTests = 0;
    for (auto& t : testing::registry()) {
        if (skipSlow && t.slow) continue;
        if (onlySlow && !t.slow) continue;
        if (!filters.empty()) {
            bool match = false;
            for (auto& f : filters) match |= t.name.find(f) != std::string::npos;
            if (!match) continue;
        }
        testing::g_current = t.name;
        int before = testing::g_failures;
        auto start = std::chrono::steady_clock::now();
        try {
            t.fn();
        } catch (const std::exception& e) {
            testing::report_failure(__FILE__, __LINE__, std::string("exception: ") + e.what());
        }
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
        bool ok = testing::g_failures == before;
        failedTests += !ok;
        ++run;
        std::cout << (ok ? "[ OK ] " : "[FAIL] ") << t.name << " (" << ms << " ms)\n";
    }
    std::cout << "\n" << run - failedTests << "/" << run << " tests passed, " << testing::g_failures
              << " failed checks\n";
    teko::shutdown_engine();
    return failedTests ? 1 : 0;
}
