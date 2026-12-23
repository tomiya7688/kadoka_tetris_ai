#include "kadoka/tetris/cpu_controller.hpp"

#include "kadoka/tetris/cpu_reachable_search.hpp"
#include "kadoka/tetris/lookahead_search.hpp"

#include <stdexcept>

namespace kadoka::tetris {

/*
{
  "責務": { "decide_cpu": "盤面・ミノ・強さ・攻守の状況から CPU の1回分の決定を純関数として返す" },
  "処理": [
    "強さから探索プロファイルを得て、その探索の深さを検査する",
    "状況から攻守モードを選び、基礎の重みをそのモードの倍率で調整する",
    "探索の深さが2以上なら、到達可能な配置（横移動と回転キック）を根の候補として、次のミノを使う先読みで最良の配置を選ぶ",
    "探索の深さが1なら、出発点から到達可能な配置（横移動と回転キック）から最良の配置を選ぶ",
    "攻守モードの重み・行動間隔を決定へ詰めて返す"
  ],
  "引数": {
    "board": "配置先の盤面。変更しない",
    "current": "操作中のミノの種類",
    "next": "先読みに使う次のミノの列（先頭から順に使う）",
    "base_weights": "攻守モードの倍率を掛ける前の盤面評価の重み",
    "strength": "CPUの強さの段階",
    "situation": "攻守の切替判定に使う盤面と妨害の状態"
  },
  "戻り値": { "decision": "配置・攻守モード・モードの重み・行動間隔をまとめた決定" },
  "副作用": { "なし": "board・base_weights・situation を変更せず、外部状態も変更しない" },
  "エラー": {
    "std::invalid_argument": "探索の深さが1未満の場合（現行の定義では発生しない防御的な検査）",
    "伝播": "未知のミノ種別などで enumerate_hard_drop_placements 等から std::invalid_argument が伝播する"
  },
  "補足": [
    "置ける候補が無い場合は placement が空になり、例外は送出しない",
    "行動間隔は search_profile_for の値をそのまま返す",
    "深さ1の出発点は GameState::spawn と同じ ((盤面の幅 - 4) / 2, 0) とする",
    "深さ2以上の先読みの根の候補も到達可能な配置（横移動と回転キック）とし、深さ1と同じ候補集合を使う（次のミノの候補はハードドロップ候補のまま）",
    "ホールドは扱わない"
  ]
}
*/
CpuDecision decide_cpu(const Board& board, PieceType current, const std::vector<PieceType>& next,
                       const BoardWeights& base_weights, CpuStrength strength, const VersusModeInput& situation) {
    // 強さから探索プロファイルを得て、深さが有効範囲かを検査する。
    const SearchProfile profile = search_profile_for(strength);
    if (!is_valid_search_depth(profile.search_depth)) {
        throw std::invalid_argument("search_depth must be at least 1");
    }

    // 状況から攻守モードを選び、基礎の重みをそのモードの倍率で調整する。
    const VersusMode mode = select_versus_mode(situation);
    const BoardWeights scaled_weights = scale_board_weights(base_weights, mode);

    CpuDecision decision{};
    decision.mode = mode;
    decision.mode_weights = mode_weights(mode);
    decision.action_interval_ticks = profile.action_interval_ticks;

    // 深さが2以上なら次のミノを使う先読みで選ぶ。根の候補は到達可能な配置とし、次のミノの候補はハードドロップ候補のままにする。
    if (profile.search_depth >= 2) {
        decision.placement = best_placement_lookahead(board, current, next, scaled_weights, profile.search_depth,
                                                      profile.lookahead_discount);
    } else {
        // 深さ1は現在のミノだけで選び、出発点は GameState::spawn と同じ位置にする。
        const int spawn_x = (board.width() - 4) / 2;
        const int spawn_y = 0;
        decision.placement = best_placement_reachable(board, current, spawn_x, spawn_y, scaled_weights);
    }
    return decision;
}

} // namespace kadoka::tetris
