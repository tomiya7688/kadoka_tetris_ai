#pragma once

#include <array>
#include <cstdint>

namespace kadoka::tetris {

/*
{
  "責務": { "PieceType": "テトロミノの7種類の形状を識別する" },
  "補足": ["値はI, O, T, S, Z, J, Lの順に割り当てる", "基底型はstd::uint8_tである"]
}
*/
enum class PieceType : std::uint8_t {
    I,
    O,
    T,
    S,
    Z,
    J,
    L,
};

/*
{
  "責務": { "Offset": "基準座標からの相対位置を表す" },
  "フィールド": { "x": "基準座標からの列方向の差", "y": "基準座標からの行方向の差" },
  "補足": ["operator==はメンバごとの比較として既定生成される"]
}
*/
struct Offset {
    int x{};
    int y{};

    /*
    {
      "責務": { "operator==": "2つのOffsetが同じ相対位置かを比較する" },
      "処理": ["xとyをメンバごとに比較する"],
      "引数": { "lhs": "比較する左辺のOffset", "rhs": "比較する右辺のOffset" },
      "戻り値": { "result": "xとyが両方一致すればtrue" },
      "補足": ["比較は既定生成されるため、独自の処理は持たない"]
    }
    */
    friend constexpr bool operator==(Offset, Offset) = default;
};

/*
{
  "責務": { "Position": "盤面上の座標を表す" },
  "フィールド": { "x": "盤面の列番号", "y": "盤面の行番号（隠し行を含む上端を0とする）" },
  "補足": ["operator==はメンバごとの比較として既定生成される"]
}
*/
struct Position {
    int x{};
    int y{};

    /*
    {
      "責務": { "operator==": "2つのPositionが同じ盤面座標かを比較する" },
      "処理": ["xとyをメンバごとに比較する"],
      "引数": { "lhs": "比較する左辺のPosition", "rhs": "比較する右辺のPosition" },
      "戻り値": { "result": "xとyが両方一致すればtrue" },
      "補足": ["比較は既定生成されるため、独自の処理は持たない"]
    }
    */
    friend constexpr bool operator==(Position, Position) = default;
};

/*
{
  "責務": { "Tetromino": "ミノの種類と、基準座標からの4セルの相対位置を保持する" },
  "フィールド": {
    "kind": "ミノの種類",
    "cells": "基準座標からの4セルの相対位置"
  },
  "補足": ["盤面への配置時は、cellsの各値に基準座標を加えて盤面座標を求める"]
}
*/
struct Tetromino {
    PieceType kind{PieceType::I};
    std::array<Offset, 4> cells{};
};

/*
{
  "責務": { "make_tetromino": "指定した種類の標準形状のミノを作る" },
  "処理": ["kindに対応する4セルの相対位置を選ぶ", "kindと4セルを持つTetrominoを返す"],
  "引数": { "kind": "作成するミノの種類" },
  "戻り値": { "piece": "kindの標準形状を持つTetromino" },
  "エラー": { "std::invalid_argument": "kindが未知の値の場合に送出する" }
}
*/
[[nodiscard]] Tetromino make_tetromino(PieceType kind);

}  // namespace kadoka::tetris
