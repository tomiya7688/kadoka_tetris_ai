#include "kadoka/tetris/board_evaluator.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace kadoka::tetris {

namespace {

/*
{
  "責務": { "validate_inputs": "盤面寸法・占有セル・消去行数が評価の前提を満たすか検査する" },
  "処理": [
    "widthとheightが1以上か調べる",
    "cleared_linesが0以上か調べる",
    "各占有セルが盤面内にあるか調べる"
  ],
  "引数": {
    "width": "盤面の列数",
    "height": "盤面の行数",
    "occupied": "占有セルの座標一覧",
    "cleared_lines": "消去行数"
  },
  "戻り値": [],
  "エラー": { "std::invalid_argument": "いずれかの前提を満たさない場合" }
}
*/
void validate_inputs(int width, int height, const std::vector<Position>& occupied, int cleared_lines) {
    // 盤面寸法は1以上でなければ評価の対象にならない
    if (width < 1 || height < 1) {
        throw std::invalid_argument("BoardEvaluator: width and height must be at least 1");
    }
    // 消去行数は負にならない
    if (cleared_lines < 0) {
        throw std::invalid_argument("BoardEvaluator: cleared_lines must not be negative");
    }
    // 占有セルが盤面の外にあると列高の計算が壊れる
    for (const Position& cell : occupied) {
        if (cell.x < 0 || cell.x >= width || cell.y < 0 || cell.y >= height) {
            throw std::invalid_argument("BoardEvaluator: occupied cell is out of range");
        }
    }
}

/*
{
  "責務": { "to_grid_index": "盤面座標を格子配列の添字へ変換する" },
  "処理": ["yに列数を掛けてxを加える"],
  "引数": {
    "x": "列番号（検証済み）",
    "y": "行番号（検証済み）",
    "width": "盤面の列数"
  },
  "戻り値": { "index": "格子配列上の添字" },
  "補足": ["呼び出し元が座標の範囲を検証している前提"]
}
*/
std::size_t to_grid_index(int x, int y, int width) {
    return static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x);
}

} // namespace

BoardEvaluator::BoardEvaluator(BoardWeights weights) : weights_(weights) {}

double BoardEvaluator::score(int width, int height, const std::vector<Position>& occupied, int cleared_lines) const {
    validate_inputs(width, height, occupied, cleared_lines);

    // 占有セルを格子へ展開し、同じセルの重複を1つにまとめる
    std::vector<std::uint8_t> grid(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), 0U);
    for (const Position& cell : occupied) {
        grid[to_grid_index(cell.x, cell.y, width)] = 1U;
    }

    // 列ごとに、最上の占有行から列高を求める（空列は0）
    std::vector<int> heights(static_cast<std::size_t>(width), 0);
    // 穴の数と、穴の上にある占有セル数の合計
    int holes = 0;
    int covered_hole_cells = 0;
    for (int x = 0; x < width; ++x) {
        int seen_blocks = 0;
        bool found_top = false;
        for (int y = 0; y < height; ++y) {
            if (grid[to_grid_index(x, y, width)] != 0U) {
                // 最初に見つかった占有セルの行から列高を決める
                if (!found_top) {
                    heights[static_cast<std::size_t>(x)] = height - y;
                    found_top = true;
                }
                ++seen_blocks;
            } else if (seen_blocks > 0) {
                // 占有セルの下にある空セルは穴として数え、その上の占有セル数を加える
                ++holes;
                covered_hole_cells += seen_blocks;
            }
        }
    }

    // 隣接列の高さ差の和
    int bumpiness = 0;
    for (std::size_t x = 0; x + 1 < heights.size(); ++x) {
        const int left = heights[x];
        const int right = heights[x + 1];
        bumpiness += (left > right) ? (left - right) : (right - left);
    }

    // 列高の合計と最大列高
    int aggregate_height = 0;
    for (const int h : heights) {
        aggregate_height += h;
    }
    const int max_height = heights.empty() ? 0 : *std::max_element(heights.begin(), heights.end());

    // 旧版と同じ順序で項を加算する
    double total = static_cast<double>(cleared_lines) * weights_.cleared_lines;
    total += static_cast<double>(aggregate_height) * weights_.aggregate_height;
    total += static_cast<double>(max_height) * weights_.max_height;
    total += static_cast<double>(holes) * weights_.holes;
    total += static_cast<double>(covered_hole_cells) * weights_.covered_hole_cells;
    total += static_cast<double>(bumpiness) * weights_.bumpiness;
    return total;
}

const BoardWeights& BoardEvaluator::weights() const noexcept {
    return weights_;
}

} // namespace kadoka::tetris
