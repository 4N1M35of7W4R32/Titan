// Basic hand-written evaluation: a placeholder baseline until the Phase 4 network.
#pragma once

#include "position.h"

namespace titan {

// Centipawns from the side to move's point of view.
int evaluate(const Position& pos);

// Mating a lone king needs technique that neither the piece tables nor the
// network supplies. Returns true and sets `score` (side to move) if it applies.
bool evaluate_mop_up(const Position& pos, int& score);

}  // namespace titan
