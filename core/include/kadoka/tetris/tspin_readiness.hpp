#pragma once

#include "kadoka/tetris/tetromino.hpp"

#include <string_view>
#include <vector>

namespace kadoka::tetris::tspin_readiness {

// {
//   責務: [kReadinessId: 旧版 VisibleTSpinReadinessEvaluator の識別子を保持する]
//   補足: [旧版の ID "visible-t-spin-readiness-v1" と同じ文字列を使う]
// }
inline constexpr std::string_view kReadinessId = "visible-t-spin-readiness-v1";

/*
{
  "責務": { "best_attack": "可視盤面の幾何形から、将来の T ミノが作れる T-Spin の最大基本攻撃量を求める" },
  "処理": [
    "幅か高さが0以下なら0を返す",
    "各行の空きが1〜3セルの行を消去候補として集める",
    "T の4回転それぞれについて、盤面内の全ての位置を走査する",
    "既存セルと重なる配置、どの候補行も埋めない配置、まだ下へ落とせる配置を除外する",
    "旧版と同じ3隅判定（上端外は未知として扱う）で T-Spin 配置か確かめる",
    "完成行数とパーフェクトクリアの有無から攻撃量を求め、最大値を残す"
  ],
  "引数": {
    "cells": "ロック済みの可視セルの座標（重複があっても同じ意味を持つ）",
    "width": "盤面の幅",
    "height": "盤面の高さ（可視行数）"
  },
  "戻り値": { "attack": "到達しうる T-Spin の最大の基本攻撃量。候補が無ければ0" },
  "副作用": { "なし": "入力を変更せず、状態も持たない" },
  "エラー": { "なし": "不正な寸法や範囲外の座標は例外にせず、判定から外すか0を返す" },
  "補足": [
    "旧版 visible_t_spin_readiness.py の VisibleTSpinReadinessEvaluator.best_attack と同じ条件・同じ値を返す",
    "判定は is_t_spin_placement（上端外を占有扱いにしない）と attack_for_clear を再利用する",
    "到達可能性は探索しない。長期の準備度を測る軽い指標である"
  ]
}
*/
[[nodiscard]] int best_attack(const std::vector<Position>& cells, int width, int height);

} // namespace kadoka::tetris::tspin_readiness
