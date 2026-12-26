#include "kadoka/tetris/runtime/cpu_weights.hpp"

#include "kadoka/tetris/board_evaluator.hpp"
#include "kadoka/tetris/runtime/cpu_config.hpp"

#include <cassert>
#include <cmath>

using namespace kadoka::tetris;
using namespace kadoka::tetris::runtime;

namespace {

// 比較に使う許容誤差（倍精度の重みの一致を確認する）
constexpr double kTolerance = 1e-12;

/*
{
  "責務": { "near": "2つの重みの値が許容誤差以内で一致するかを返す" },
  "処理": ["差の絶対値が許容誤差以下なら true を返す"],
  "引数": {
    "actual": "写した後の値",
    "expected": "期待する値"
  },
  "戻り値": { "near": "許容誤差以内なら true" }
}
*/
bool near(double actual, double expected) {
    return std::fabs(actual - expected) <= kTolerance;
}

}  // namespace

// {
//   責務: [main: weights_from_cpu_config の既定一致と単一項目の変化のみを検証する]
//   処理: [1: 既定設定を写した結果が既定の BoardWeights と一致することを検証する 2: 1項目だけ変えた設定を写すと、その項目だけが変わることを検証する]
//   引数: [なし]
//   戻り値: [全assertが成立すれば0。失敗時は assert により非0で終了する]
// }
int main() {
    // 1. 既定設定を写すと、既定の BoardWeights の各フィールドと一致する
    {
        const BoardWeights expected{};
        const BoardWeights actual = weights_from_cpu_config(default_cpu_config());
        assert(near(actual.cleared_lines, expected.cleared_lines));
        assert(near(actual.aggregate_height, expected.aggregate_height));
        assert(near(actual.max_height, expected.max_height));
        assert(near(actual.holes, expected.holes));
        assert(near(actual.covered_hole_cells, expected.covered_hole_cells));
        assert(near(actual.bumpiness, expected.bumpiness));
    }

    // 2. 1項目だけ変えた設定を写すと、その項目だけが変わる（残りは既定値のまま）
    {
        CpuConfig config = default_cpu_config();
        config.weights.holes = -9.5;
        const BoardWeights actual = weights_from_cpu_config(config);
        const BoardWeights expected{};
        assert(near(actual.holes, -9.5));
        assert(near(actual.cleared_lines, expected.cleared_lines));
        assert(near(actual.aggregate_height, expected.aggregate_height));
        assert(near(actual.max_height, expected.max_height));
        assert(near(actual.covered_hole_cells, expected.covered_hole_cells));
        assert(near(actual.bumpiness, expected.bumpiness));
    }

    return 0;
}
