// Exact play for king, bishop and knight against a lone king, the one basic mate
// that search and evaluation do not reliably find. The distance-to-mate table is
// computed by retrograde analysis the first time it is needed (about 50 MB).
#pragma once

#include <optional>

#include "position.h"

namespace titan::kbnk {

// Whether the position is this ending, for either colour.
bool applies(const Position& pos);

// Building the table takes a few seconds. prepare() starts that in the background;
// ready() says whether distance() will answer at once.
void prepare();
bool ready();

// Plies to mate with best play, or nothing for a draw. Requires applies(pos).
std::optional<int> distance(const Position& pos);

}  // namespace titan::kbnk
