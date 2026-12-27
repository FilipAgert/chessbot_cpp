#pragma once
#include <cstddef>
namespace Parameters {
inline int const DELTA_THRESHHOLD = 326; // safety margin for delta pruning.
inline int const ASPIRATION_WINDOW = 48;
inline float const ASPIRATION_SCALING = 4;

inline const float REDUCTION_OFFSET = 0.88;
inline const float REDUCTION_MULT = 0.57;

inline int const NULLMOVE_R = 2;

inline const int MC_R = 4; // Reduced search depth.
inline const int MC_C = 3; // Counter. If num moves >= beta in first M moves, prune branch.
inline const int MC_M = 6; // M > C, number of moves to check

inline const int FUTILITY_PRUNING_MARGIN = 74;
inline const int RFP_DEPTH_SCALE = 142;
inline size_t const NUM_KILLER_MOVES = 2;

inline const int see_quiet_prune_lin = -50;
inline const int see_quiet_prune_const = -50;

}; // namespace Parameters