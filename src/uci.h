// TekoEngine - uci.h: Universal Chess Interface front end.
#pragma once

#include <string>

namespace teko {

class Position;

namespace UCI {
void loop(int argc, char* argv[]);
}  // namespace UCI

}  // namespace teko
