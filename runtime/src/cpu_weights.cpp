#include "kadoka/tetris/runtime/cpu_weights.hpp"

namespace kadoka::tetris::runtime {

// CPU設定の重み6項目を BoardWeights へ同名のフィールドとして写す（値は加工しない）
BoardWeights weights_from_cpu_config(const CpuConfig& config) {
    // 同名の項目どうしを代入する。新しい値の生成や丸めは行わない
    BoardWeights weights{};
    weights.cleared_lines = config.weights.cleared_lines;
    weights.aggregate_height = config.weights.aggregate_height;
    weights.max_height = config.weights.max_height;
    weights.holes = config.weights.holes;
    weights.covered_hole_cells = config.weights.covered_hole_cells;
    weights.bumpiness = config.weights.bumpiness;
    return weights;
}

}  // namespace kadoka::tetris::runtime
