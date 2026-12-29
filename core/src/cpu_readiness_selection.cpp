#include "kadoka/tetris/cpu_readiness_selection.hpp"

#include <stdexcept>

namespace kadoka::tetris {

/*
{
  "責務": { "readiness_value": "基礎火力と T-Spin 準備度、パーフェクトクリア準備度を攻守モードの重みで合成する" },
  "処理": [
    "入力の負の値を検査し、負があれば std::invalid_argument を送出する",
    "mode_weights で攻守モードの重みを求める",
    "3つの積の和を計算して返す"
  ],
  "引数": {
    "mode": "攻守モード",
    "attack_base": "基礎火力",
    "tspin_best_attack": "T-Spin 準備度の値",
    "perfect_clear_score": "パーフェクトクリア準備度の値"
  },
  "戻り値": { "value": "合成された準備度の値" },
  "副作用": { "なし": "引数を変更せず、外部状態も変更しない" },
  "エラー": { "std::invalid_argument": "いずれかの入力が負の場合" },
  "補足": ["Defense では PC の重みが 0 のため、perfect_clear_score は結果に影響しない"]
}
*/
double readiness_value(VersusMode mode, int attack_base, int tspin_best_attack, int perfect_clear_score) {
    // 負の入力は意味を持たないため、計算前に拒否する
    if (attack_base < 0) {
        throw std::invalid_argument("attack_base は0以上である必要があります");
    }
    if (tspin_best_attack < 0) {
        throw std::invalid_argument("tspin_best_attack は0以上である必要があります");
    }
    if (perfect_clear_score < 0) {
        throw std::invalid_argument("perfect_clear_score は0以上である必要があります");
    }

    const ModeWeights weights = mode_weights(mode);
    return weights.attack_weight * static_cast<double>(attack_base) +
           weights.tspin_readiness_weight * static_cast<double>(tspin_best_attack) +
           weights.perfect_clear_readiness_weight * static_cast<double>(perfect_clear_score);
}

} // namespace kadoka::tetris
