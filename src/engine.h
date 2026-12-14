// TekoEngine - engine.h: one-time initialisation of all engine tables.
#pragma once

namespace teko {

void init_engine();      // bitboards, zobrist keys, evaluation tables, bitbases, threads
void shutdown_engine();  // stop and join helper threads, free tablebases

}  // namespace teko
