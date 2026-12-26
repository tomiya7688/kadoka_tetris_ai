#pragma once

#include "kadoka/tetris/versus_mode.hpp"

namespace kadoka::tetris {

/*
{
  "責務": { "readiness_value": "基礎火力と T-Spin 準備度、パーフェクトクリア準備度を攻守モードの重みで合成し、手の準備度の値を返す" },
  "処理": [
    "入力のいずれかが負なら std::invalid_argument を送出する",
    "mode_weights(mode) で攻守モードの3つの重みを求める",
    "attack_weight * attack_base と tspin_readiness_weight * tspin_best_attack と perfect_clear_readiness_weight * perfect_clear_score を足し合わせる",
    "合計値を返す"
  ],
  "引数": {
    "mode": "攻守モード。重みの決定に使う",
    "attack_base": "基礎火力（呼び出し側が与える）。0以上",
    "tspin_best_attack": "T-Spin 準備度の値（tspin_readiness::best_attack の結果など）。0以上",
    "perfect_clear_score": "パーフェクトクリア準備度の値（perfect_clear_readiness_score の結果）。0以上"
  },
  "戻り値": { "value": "3つの値を攻守モードの重みで合成した準備度の値" },
  "副作用": { "なし": "引数を変更せず、状態も持たない" },
  "エラー": { "std::invalid_argument": "attack_base、tspin_best_attack、perfect_clear_score のいずれかが負の場合に送出する" },
  "補足": [
    "Defense では perfect_clear_readiness_weight が 0 のため、perfect_clear_score は結果に影響しない",
    "重みの値は mode_weights の値をそのまま使う"
  ]
}
*/
[[nodiscard]] double readiness_value(VersusMode mode, int attack_base, int tspin_best_attack, int perfect_clear_score);

} // namespace kadoka::tetris
