// Syzygy tablebase probing through the Fathom library.
#pragma once

#include <string>

#include "movegen.h"

namespace titan::tb {

constexpr int WIN_SCORE = 29000;  // below every mate score

// Loads tables from a directory list. Returns the largest piece count found.
int  init(const std::string& path);
int  largest();
// Result for the side to move; false if not available. Safe from any thread.
bool probe_wdl(const Position& pos, int& score);
// DTZ-optimal move at the root; false if not available. Not thread safe.
bool probe_root(const Position& pos, Move& best, int& score);

}  // namespace titan::tb
