// TekoEngine - thread.h: a thread with room for the deepest search.
//
// The search calls itself for every move it looks ahead, and each call keeps
// about 3 KB on the stack. A std::thread gets as much as the system gives by
// default, which is only 512 KB on macOS. The search threads ask for 8 MB.
//
// Copyright (C) 2026 sigmamarko
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#ifdef _WIN32

#include <thread>

namespace teko {
using BigStackThread = std::thread;  // the linker sets the size (CMakeLists.txt)
}

#else

#include <pthread.h>

#include <functional>
#include <memory>
#include <system_error>
#include <utility>

namespace teko {

class BigStackThread {
  public:
    BigStackThread() = default;
    explicit BigStackThread(std::function<void()> f) {
        auto job = std::make_unique<Job>(std::move(f));
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setstacksize(&attr, 8 * 1024 * 1024);
        const int error = pthread_create(&id, &attr, run, job.get());
        pthread_attr_destroy(&attr);
        if (error) throw std::system_error(error, std::generic_category(), "cannot start a thread");
        job.release();  // run() has it now
    }
    void join() { pthread_join(id, nullptr); }

  private:
    using Job = std::function<void()>;
    static void* run(void* p) {
        const std::unique_ptr<Job> job(static_cast<Job*>(p));
        (*job)();
        return nullptr;
    }

    pthread_t id{};
};

}  // namespace teko

#endif
