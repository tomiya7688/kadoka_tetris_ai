#pragma once

#include "kadoka/tetris/tetromino.hpp"

#include <vector>

namespace kadoka::tetris {

/*
{
  "責務": { "BoardWeights": "盤面評価の各項に掛ける重みを保持する" },
  "フィールド": {
    "cleared_lines": "消去行数に掛ける重み（既定値 3.0）",
    "aggregate_height": "列高の合計に掛ける重み（既定値 -0.35）",
    "max_height": "最大列高に掛ける重み（既定値 -0.45）",
    "holes": "穴の数に掛ける重み（既定値 -7.0）",
    "covered_hole_cells": "穴の上の占有セル数の合計に掛ける重み（既定値 -1.25）",
    "bumpiness": "隣接列の高さ差の和に掛ける重み（既定値 -0.25）"
  },
  "補足": ["旧 Python の VisibleBoardWeights と同じ既定値を持つ", "重みは集約しない単純な構造体として扱う"]
}
*/
struct BoardWeights {
    double cleared_lines{3.0};
    double aggregate_height{-0.35};
    double max_height{-0.45};
    double holes{-7.0};
    double covered_hole_cells{-1.25};
    double bumpiness{-0.25};
};

/*
{
  "責務": { "BoardEvaluator": "占有セルの集合から盤面の評価点数を純関数として算出する" },
  "フィールド": { "weights_": "評価に使う重み" },
  "処理": [
    "盤面寸法と占有セルの範囲を検証する",
    "列高・穴・被覆セル・凹凸・最大高を求める",
    "重みを掛けて合計した点数を返す"
  ],
  "副作用": { "なし": "盤面や外部状態を変更しない" },
  "補足": [
    "y座標の原点は上端の0で、列高は height - 最上占有行 で求める",
    "旧 Python の visible_board_evaluator.py と同じ式を使う（max_height・holes は二乗ではなく線形）"
  ]
}
*/
class BoardEvaluator {
  public:
    /*
    {
      "責務": { "BoardEvaluator::BoardEvaluator": "重みを指定して評価器を作る" },
      "処理": ["重みを保持する"],
      "引数": { "weights": "評価に使う重み。省略時は既定値" },
      "戻り値": [],
      "エラー": {},
      "補足": ["既定値は BoardWeights の既定値と一致する"]
    }
    */
    explicit BoardEvaluator(BoardWeights weights = {});

    /*
    {
      "責務": { "BoardEvaluator::score": "盤面の占有セルから評価点数を求める" },
      "処理": [
        "盤面寸法・占有セル・消去行数を検証する",
        "占有セルを列ごとの判定に使う格子へ展開する",
        "列高・穴・被覆セル・凹凸・最大高を求める",
        "消去行数と各項の重み積を旧版の順に合計する"
      ],
      "引数": {
        "width": "盤面の列数（1以上）",
        "height": "盤面の行数（1以上。y=0が上端）",
        "occupied": "占有セルの座標一覧（x は 0 以上 width 未満、y は 0 以上 height 未満）",
        "cleared_lines": "今回の手で消去した行数（0以上）"
      },
      "戻り値": { "score": "評価点数。値が大きいほど望ましい" },
      "エラー": {
        "std::invalid_argument": "width または height が 1 未満、占有セルが範囲外、cleared_lines が負の場合"
      },
      "補足": ["空の占有セル集合では 0 を返す", "重複したセルは 1 つとして扱う"]
    }
    */
    [[nodiscard]] double score(int width, int height, const std::vector<Position>& occupied,
                               int cleared_lines = 0) const;

    /*
    {
      "責務": { "BoardEvaluator::weights": "評価に使っている重みを返す" },
      "処理": ["保持している重みへの参照を返す"],
      "引数": [],
      "戻り値": { "weights": "評価器が保持する重み" },
      "補足": ["参照は評価器の生存期間内で有効"]
    }
    */
    [[nodiscard]] const BoardWeights& weights() const noexcept;

  private:
    BoardWeights weights_{};
};

} // namespace kadoka::tetris
