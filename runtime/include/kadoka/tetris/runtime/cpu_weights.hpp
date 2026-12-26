#pragma once

#include "kadoka/tetris/board_evaluator.hpp"
#include "kadoka/tetris/runtime/cpu_config.hpp"

namespace kadoka::tetris::runtime {

/*
{
  "責務": { "weights_from_cpu_config": "CPU設定の重み6項目を盤面評価の BoardWeights へ写す" },
  "処理": [
    "CpuConfig の weights の各項目を、同じ意味の BoardWeights のフィールドへそのまま代入する",
    "version は重みに関与しないため無視する",
    "変換は値の加工をせず、新しい BoardWeights を値で返す"
  ],
  "引数": { "config": "重みを写す元のCPU設定（検証済みであることを前提とする）" },
  "戻り値": { "weights": "CPU設定と同じ値を持つ盤面評価の重み" },
  "副作用": { "なし": "引数を変更せず、外部状態にも触れない" },
  "エラー": {},
  "補足": [
    "写す対応は名前から一意に決まる（同名フィールドどうし）: cleared_lines・aggregate_height・max_height・holes・covered_hole_cells・bumpiness",
    "6項目の名前は CpuConfig と BoardWeights で一致しているため、曖昧な対応はない",
    "値の範囲検査は parse_cpu_config の責務であり、この関数では行わない"
  ]
}
*/
BoardWeights weights_from_cpu_config(const CpuConfig& config);

}  // namespace kadoka::tetris::runtime
