// TekoEngine - main.cpp
#include "engine.h"
#include "uci.h"

int main(int argc, char* argv[]) {
    teko::init_engine();
    teko::UCI::loop(argc, argv);
    teko::shutdown_engine();
    return 0;
}
