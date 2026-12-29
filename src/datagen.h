// Self-play training data generation.
#pragma once

#include <cstdint>
#include <string>

namespace titan {

// Plays `games` games at about `nodes` nodes per move and writes quiet
// positions with their search score and the game result.
int datagen(const std::string& path, int games, std::uint64_t nodes, std::uint64_t seed);

}  // namespace titan
