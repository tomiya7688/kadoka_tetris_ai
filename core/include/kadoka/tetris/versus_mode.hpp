#pragma once

#include "kadoka/tetris/board_evaluator.hpp"

namespace kadoka::tetris {

/*
{
  "責務": { "VersusMode": "対戦中の攻守の切替を表す" },
  "値": {
    "Defense": "被害を避けることを優先する",
    "Neutral": "通常の攻撃と準備を両立する",
    "Pressure": "相手への攻撃を優先する"
  },
  "補足": ["旧 Python の攻守切替規則を原文のまま移したもの"]
}
*/
enum class VersusMode { Defense, Neutral, Pressure };

/*
{
  "責務": { "VersusModeInput": "攻守の切替判定に使う盤面と妨害の状態を保持する" },
  "フィールド": {
    "own_height": "自分の盤面の最大列高",
    "incoming_garbage": "自分に届く予定のお邪魔ライン数",
    "opponent_height": "相手の盤面の最大列高",
    "opponent_incoming_garbage": "相手に届く予定のお邪魔ライン数"
  },
  "副作用": { "なし": "値を保持するだけで外部状態を変更しない" },
  "補足": ["単純な集約構造体として扱う"]
}
*/
struct VersusModeInput {
    int own_height{0};
    int incoming_garbage{0};
    int opponent_height{0};
    int opponent_incoming_garbage{0};
};

/*
{
  "責務": { "ModeWeights": "攻守モードごとに攻撃と準備の重みを保持する" },
  "フィールド": {
    "attack_weight": "攻撃の重み",
    "tspin_readiness_weight": "T-Spin 準備の重み",
    "perfect_clear_readiness_weight": "パーフェクトクリア準備の重み"
  },
  "補足": ["重みは集約しない単純な構造体として扱う"]
}
*/
struct ModeWeights {
    double attack_weight{0.0};
    double tspin_readiness_weight{0.0};
    double perfect_clear_readiness_weight{0.0};
};

/*
{
  "責務": { "select_versus_mode": "盤面と妨害の状態から攻守モードを純関数として選ぶ" },
  "処理": [
    "自分に届く妨害が3行以上、または自分の最大列高が15以上なら Defense を返す（最優先）",
    "そうでなく相手の最大列高が14以上、または相手に届く妨害が4行以上なら Pressure を返す",
    "それ以外は Neutral を返す"
  ],
  "引数": { "in": "攻守の切替判定に使う盤面と妨害の状態" },
  "戻り値": { "mode": "選ばれた攻守モード" },
  "副作用": { "なし": "引数を変更せず、外部状態も変更しない" },
  "補足": ["Defense と Pressure が同時に成立する場合は Defense を優先する"]
}
*/
[[nodiscard]] VersusMode select_versus_mode(const VersusModeInput& in);

/*
{
  "責務": { "mode_weights": "攻守モードに対応する攻撃と準備の重みを返す" },
  "処理": [
    "Defense は攻撃 1.0、T-Spin 準備 0.25、パーフェクトクリア準備 0.0 を返す",
    "Neutral は攻撃 2.0、T-Spin 準備 0.75、パーフェクトクリア準備 0.5 を返す",
    "Pressure は攻撃 4.0、T-Spin 準備 1.25、パーフェクトクリア準備 1.0 を返す"
  ],
  "引数": { "m": "攻守モード" },
  "戻り値": { "weights": "モードに対応する重み" },
  "副作用": { "なし": "外部状態を変更しない" },
  "補足": ["列挙値が定義外の場合は Neutral と同じ重みを返す"]
}
*/
[[nodiscard]] ModeWeights mode_weights(VersusMode m);

/*
{
  "責務": { "scale_board_weights": "攻守モードに応じて盤面評価の重みを倍率で調整する" },
  "処理": [
    "Defense は消去行を 1.25、集計高を 1.35、最大高を 1.50、穴を 1.40、被覆セルを 1.50、凹凸を 1.10 倍する",
    "Pressure は消去行を 1.75、集計高を 0.85、最大高を 0.85、凹凸を 0.90 倍し、穴と被覆セルは変えない",
    "Neutral は base をそのまま返す"
  ],
  "引数": {
    "base": "調整前の盤面評価の重み",
    "m": "攻守モード"
  },
  "戻り値": { "weights": "モードに応じて倍率を掛けた盤面評価の重み" },
  "副作用": { "なし": "base を変更せず、外部状態も変更しない" },
  "補足": ["倍率は旧 Python の規則と同じ値を使う"]
}
*/
[[nodiscard]] BoardWeights scale_board_weights(const BoardWeights& base, VersusMode m);

} // namespace kadoka::tetris
