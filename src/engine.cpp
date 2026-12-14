// TekoEngine - engine.cpp
#include "engine.h"

#include "bitboard.h"
#include "position.h"

namespace teko {

void init_engine() {
    static bool done = false;
    if (done) return;
    done = true;
    Bitboards::init();
    Position::init();
}

void shutdown_engine() {}

}  // namespace teko
