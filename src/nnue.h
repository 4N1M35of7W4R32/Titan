// Efficiently updatable network: (768 -> 128) x 2 perspectives -> 1, with a
// squared clipped ReLU, quantised to int16.
#pragma once

#include <cstdint>
#include <string>

#include "position.h"

namespace titan::nnue {

constexpr int INPUTS = 768;
constexpr int HIDDEN = 128;
constexpr int QA     = 255;  // input layer scale
constexpr int QB     = 64;   // output weight scale
constexpr int SCALE  = 400;  // network output 1.0 = 400 centipawns

struct alignas(32) Accumulator {
    std::int16_t v[2][HIDDEN];  // indexed by perspective
};

inline int feature(Color perspective, Piece p, Square s) {
    return ((color_of(p) == perspective ? 0 : 6) + type_of(p)) * 64
         + (perspective == WHITE ? s : s ^ 56);
}

bool loaded();
// Loads a network file; on failure the previous network stays in use.
bool load_file(const std::string& path);
bool load_embedded();  // the network compiled into the binary, if any

void refresh(const Position& pos, Accumulator& acc);
// Computes the accumulator after `m`. Call before the move is made on `pos`.
void update(const Position& pos, Move m, const Accumulator& from, Accumulator& to);

int evaluate(const Accumulator& acc, Color sideToMove);
int evaluate_scalar(const Accumulator& acc, Color sideToMove);  // reference kernel
const char* kernel_name();

}  // namespace titan::nnue
