#pragma once

#include "board_layout.hpp"

#include <vector>

namespace kadoka::tetris::view {

// {
//   責務: [lines_bar_rects: 残ライン数を、小さな正方形の並びとして描く矩形一覧へ変換する純関数]
//   処理: [1: cell_size と columns を検査する 2: lines が0以下なら空を返す 3: i 番目の正方形を左上から右へ columns 個ずつ折り返して配置する]
//   引数: [lines: 残ライン数 / cell_size: 1つの正方形の一辺（ピクセル、1以上） / origin_x・origin_y: 並びの左上の座標（ピクセル） / columns: 1行に並べる個数（1以上）]
//   戻り値: [残ライン数ぶんの矩形の一覧。lines が0以下なら空]
//   副作用: [なし]
//   エラー: [cell_size が1未満、または columns が1未満のとき std::invalid_argument。引数の検査は lines の値に関係なく先に行う]
//   補足: [正方形どうしに隙間は入れない。隣の正方形との間隔は cell_size で決まる。SDL に依存しない]
// }
[[nodiscard]] std::vector<CellRect> lines_bar_rects(
    int lines,
    int cell_size,
    int origin_x,
    int origin_y,
    int columns);

}  // namespace kadoka::tetris::view
