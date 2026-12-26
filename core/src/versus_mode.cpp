#include "kadoka/tetris/versus_mode.hpp"

namespace kadoka::tetris {

/*
{
  "責務": { "select_versus_mode": "盤面と妨害の状態から攻守モードを純関数として選ぶ" },
  "処理": [
    "自分の妨害が3以上、または自分の最大列高が15以上なら Defense を返す",
    "そうでなく相手の最大列高が14以上、または相手の妨害が4以上なら Pressure を返す",
    "それ以外は Neutral を返す"
  ],
  "引数": { "in": "攻守の切替判定に使う盤面と妨害の状態" },
  "戻り値": { "mode": "選ばれた攻守モード" },
  "副作用": { "なし": "引数を変更せず、外部状態も変更しない" },
  "補足": ["Defense の判定を先に行うため、両方成立時は Defense になる"]
}
*/
VersusMode select_versus_mode(const VersusModeInput& in) {
    // 防御条件は最優先で判定する。
    if (in.incoming_garbage >= 3 || in.own_height >= 15) {
        return VersusMode::Defense;
    }
    // 防御条件が成立しない場合だけ圧力条件を見る。
    if (in.opponent_height >= 14 || in.opponent_incoming_garbage >= 4) {
        return VersusMode::Pressure;
    }
    return VersusMode::Neutral;
}

/*
{
  "責務": { "mode_weights": "攻守モードに対応する攻撃と準備の重みを返す" },
  "処理": [
    "Defense は攻撃 1.0、T-Spin 準備 0.25、パーフェクトクリア準備 0.0 を返す",
    "Pressure は攻撃 4.0、T-Spin 準備 1.25、パーフェクトクリア準備 1.0 を返す",
    "それ以外は Neutral の攻撃 2.0、T-Spin 準備 0.75、パーフェクトクリア準備 0.5 を返す"
  ],
  "引数": { "m": "攻守モード" },
  "戻り値": { "weights": "モードに対応する重み" },
  "副作用": { "なし": "外部状態を変更しない" },
  "補足": ["列挙値が定義外の場合は Neutral と同じ重みを返す"]
}
*/
ModeWeights mode_weights(VersusMode m) {
    switch (m) {
    case VersusMode::Defense:
        return ModeWeights{1.0, 0.25, 0.0};
    case VersusMode::Pressure:
        return ModeWeights{4.0, 1.25, 1.0};
    case VersusMode::Neutral:
    default:
        return ModeWeights{2.0, 0.75, 0.5};
    }
}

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
BoardWeights scale_board_weights(const BoardWeights& base, VersusMode m) {
    // 引数を変更せず、写しに倍率を掛けて返す。
    BoardWeights scaled = base;
    switch (m) {
    case VersusMode::Defense:
        scaled.cleared_lines *= 1.25;
        scaled.aggregate_height *= 1.35;
        scaled.max_height *= 1.50;
        scaled.holes *= 1.40;
        scaled.covered_hole_cells *= 1.50;
        scaled.bumpiness *= 1.10;
        break;
    case VersusMode::Pressure:
        scaled.cleared_lines *= 1.75;
        scaled.aggregate_height *= 0.85;
        scaled.max_height *= 0.85;
        scaled.bumpiness *= 0.90;
        break;
    case VersusMode::Neutral:
    default:
        break;
    }
    return scaled;
}

} // namespace kadoka::tetris
