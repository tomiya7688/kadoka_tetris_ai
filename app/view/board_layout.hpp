#pragma once

#include "kadoka/tetris/board.hpp"

#include <vector>

namespace kadoka::tetris::view {

// {
//   責務: [CellRect: 画面上に描く1セルの矩形を保持する]
//   フィールド: [x: 左上のx座標（ピクセル） y: 左上のy座標（ピクセル） size: 正方形の一辺（ピクセル）]
//   処理: [描画側がそのまま矩形として使える値を保持する]
//   補足: [SDL に依存しない。描画ライブラリの型へは描画側で変換する]
// }
struct CellRect {
    int x{};
    int y{};
    int size{};
};

// {
//   責務: [board_cell_rects: 盤面の可視行の占有セルを、描画用の矩形一覧へ変換する純関数]
//   処理: [1: 占有セルを可視行の範囲に限って取り出す 2: 各セルを origin_x・origin_y を左上とする cell_size の正方形へ変換する]
//   引数: [board: 変換元の盤面。変更しない / cell_size: 1セルの一辺（ピクセル、1以上） / origin_x・origin_y: 盤面の左上の座標（ピクセル）]
//   戻り値: [占有セルに対応する矩形の一覧。セルが無ければ空]
//   副作用: [なし]
//   エラー: [cell_size が1未満のとき std::invalid_argument]
//   補足: [隠し行のセルは描かない（設計書の未確定事項で、現行は表示しない方針）。y は可視行の上端を0として扱う]
// }
[[nodiscard]] std::vector<CellRect> board_cell_rects(
    const Board& board,
    int cell_size,
    int origin_x,
    int origin_y);

}  // namespace kadoka::tetris::view
