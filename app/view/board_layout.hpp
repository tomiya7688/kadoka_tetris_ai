#pragma once

#include "kadoka/tetris/active_piece.hpp"
#include "kadoka/tetris/board.hpp"
#include "kadoka/tetris/tetromino.hpp"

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

// {
//   責務: [piece_cell_rects: 操作中ピースの4セルを、可視行の位置に合わせた描画用の矩形一覧へ変換する]
//   処理: [1: ピースのセル座標を盤面座標で求める 2: 隠し行より上のセルを除く 3: 残りを origin_x・origin_y を左上とする矩形へ写す]
//   引数: [piece: 操作中ピース（盤面座標） / hidden_rows: 盤面の隠し行数 / visible_height: 可視行数 / cell_size: 1セルの一辺（1以上） / origin_x・origin_y: 盤面の左上（ピクセル）]
//   戻り値: [可視行に入るセルの矩形一覧。全セルが隠れていれば空]
//   副作用: [なし]
//   エラー: [cell_size が1未満なら std::invalid_argument]
//   補足: [盤面座標の y は隠し行を含む上端を0とする。y が hidden_rows 未満のセルは描かない]
// }
[[nodiscard]] std::vector<CellRect> piece_cell_rects(
    const ActivePiece& piece,
    int hidden_rows,
    int visible_height,
    int cell_size,
    int origin_x,
    int origin_y);

// {
//   責務: [preview_cell_rects: 次のピースの形を、プレビュー欄の左上を原点とする矩形一覧へ変換する]
//   処理: [1: 種類の基本形（回転0）のセルを取得する 2: 各セルを origin_x・origin_y を左上とする矩形へ写す]
//   引数: [kind: 表示するピースの種類 / cell_size: 1セルの一辺（1以上） / origin_x・origin_y: プレビュー欄の左上（ピクセル）]
//   戻り値: [4セルの矩形一覧]
//   副作用: [なし]
//   エラー: [cell_size が1未満なら std::invalid_argument]
//   補足: [基本形は cells() が最小座標を0へ正規化した値を返すため、欄の左上にぴったり収まる]
// }
[[nodiscard]] std::vector<CellRect> preview_cell_rects(
    PieceType kind,
    int cell_size,
    int origin_x,
    int origin_y);

}  // namespace kadoka::tetris::view
