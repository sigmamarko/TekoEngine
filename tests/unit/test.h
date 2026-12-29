// TekoEngine - minimal unit test framework.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace testing {

struct TestCase {
    std::string name;
    std::function<void()> fn;
    bool slow;
};

std::vector<TestCase>& registry();
void report_failure(const char* file, int line, const std::string& msg);

struct Registrar {
    Registrar(const char* name, std::function<void()> fn, bool slow) { registry().push_back({name, std::move(fn), slow}); }
};

}  // namespace testing

#define TEKO_TEST_IMPL(name, slow)                                         \
    static void name();                                                    \
    static testing::Registrar name##_registrar(#name, name, slow);         \
    static void name()

#define TEST(name) TEKO_TEST_IMPL(name, false)
#define SLOW_TEST(name) TEKO_TEST_IMPL(name, true)

#define CHECK(cond)                                                                   \
    do {                                                                              \
        if (!(cond)) testing::report_failure(__FILE__, __LINE__, "CHECK(" #cond ")"); \
    } while (0)

#define CHECK_MSG(cond, msg)                                                       \
    do {                                                                           \
        if (!(cond)) {                                                             \
            std::ostringstream os_;                                                \
            os_ << "CHECK(" #cond ") " << msg;                                     \
            testing::report_failure(__FILE__, __LINE__, os_.str());                \
        }                                                                          \
    } while (0)

#define CHECK_EQ(a, b)                                                                  \
    do {                                                                                \
        auto a_ = (a);                                                                  \
        auto b_ = (b);                                                                  \
        if (!(a_ == b_)) {                                                              \
            std::ostringstream os_;                                                     \
            os_ << "CHECK_EQ(" #a ", " #b ") failed: " << a_ << " != " << b_;           \
            testing::report_failure(__FILE__, __LINE__, os_.str());                     \
        }                                                                               \
    } while (0)
