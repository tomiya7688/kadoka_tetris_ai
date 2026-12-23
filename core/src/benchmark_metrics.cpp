#include "kadoka/tetris/benchmark_metrics.hpp"

#include <algorithm>
#include <cstddef>
#include <vector>

namespace kadoka::tetris {

// {
//   責務: [board_metrics: 盤面の可視領域から高さ・穴・凹凸を数える]
//   処理: [1: 列ごとに可視領域の最上の占有行を探し列高を求める 2: 最上行より下の空セルを穴に数える 3: 隣接列の高さ差を合計する]
//   引数: [board: 指標を求める盤面。隠し行の占有は数えない]
//   戻り値: [stack_height、holes、bumpinessを持つBoardMetrics。空盤面は全て0]
//   副作用: [盤面を変更しない]
//   エラー: [盤面内の座標だけを参照するため、例外を送出しない]
//   補足: [列高は board.height() から最上行の行番号を引いて求める。隠し行は最上行の探索範囲外にするため数えない]
// }
BoardMetrics board_metrics(const Board& board) {
    const int total_rows = board.height();
    // 可視領域の先頭行。隠し行より上の占有は数えない。
    const int first_visible_row = board.hidden_rows();

    std::vector<int> heights;
    heights.reserve(static_cast<std::size_t>(board.width()));
    int holes = 0;

    for (int x = 0; x < board.width(); ++x) {
        // 可視領域で最も上にある占有行を探す。見つからなければ列高は0。
        int top_row = -1;
        for (int y = first_visible_row; y < total_rows; ++y) {
            if (board.occupied(x, y)) {
                top_row = y;
                break;
            }
        }

        if (top_row < 0) {
            heights.push_back(0);
            continue;
        }

        heights.push_back(total_rows - top_row);
        // 最上行より下の空セルを穴として数える。
        for (int y = top_row; y < total_rows; ++y) {
            if (!board.occupied(x, y)) {
                ++holes;
            }
        }
    }

    // 隣接列の高さ差の合計を凹凸とする。
    int bumpiness = 0;
    for (std::size_t i = 1; i < heights.size(); ++i) {
        const int diff = heights[i - 1] - heights[i];
        bumpiness += diff < 0 ? -diff : diff;
    }

    const int stack_height = heights.empty() ? 0 : *std::max_element(heights.begin(), heights.end());

    return BoardMetrics{stack_height, holes, bumpiness};
}

} // namespace kadoka::tetris
