#pragma once

#include "kadoka/tetris/board.hpp"
#include "kadoka/tetris/board_evaluator.hpp"

namespace kadoka::tetris {

/*
{
  "責務": { "score_board": "Board の可視領域の占有状態を BoardEvaluator で評価した点数を返す純関数" },
  "処理": [
    "occupied_cells_for_evaluator で隠し行を除いた評価入力を作る",
    "BoardEvaluator(weights) の score に入力の寸法と占有セルを渡す",
    "評価点数をそのまま返す"
  ],
  "引数": {
    "board": "評価対象の盤面。変更しない",
    "weights": "評価に使う重み"
  },
  "戻り値": { "score": "評価点数。値が大きいほど望ましい" },
  "副作用": { "なし": "盤面と外部状態を変更しない" },
  "エラー": {
    "std::invalid_argument": "BoardEvaluator::score が入力の前提違反を検出した場合（通常の Board からは発生しない）"
  },
  "補足": [
    "消去行数は 0 として評価する",
    "隠し行のセルは評価対象に含めない"
  ]
}
*/
[[nodiscard]] double score_board(const Board& board, const BoardWeights& weights);

} // namespace kadoka::tetris
