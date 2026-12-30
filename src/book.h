// A small built-in opening book of well-known lines, with an optional preference
// for gambits.
#pragma once

#include <cstdint>

#include "position.h"

namespace titan::book {

// A book move for the position, or the null move when the book has none. With
// `gambits`, gambit lines are chosen wherever one passes through the position.
// `random` selects among the candidates.
Move probe(const Position& pos, bool gambits, std::uint64_t random);

// Number of lines that fail to replay legally from the start (0 if all are sound).
int broken_lines();

}  // namespace titan::book
