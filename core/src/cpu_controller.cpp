#include "kadoka/tetris/cpu_controller.hpp"

#include "kadoka/tetris/cpu_reachable_search.hpp"
#include "kadoka/tetris/lookahead_search.hpp"

#include <optional>
#include <stdexcept>
#include <vector>

namespace kadoka::tetris {

namespace {

// {
//   責務: [choose_placement: 指定のミノについて、探索の深さに応じて最良の配置候補を選ぶ]
//   処理: [1: 深さが2以上なら先読みで選ぶ 2: 深さ1なら出発点から到達可能な配置から選ぶ]
//   引数: [board: 配置先の盤面 piece: 置くミノ lookahead: 先読みに使う次のミノの列 weights: 攻守倍率済みの重み profile: 探索プロファイル]
//   戻り値: [最良の配置候補と評価点。置ける候補が無ければ空]
//   副作用: [なし]
//   補足: [深さ1の出発点は GameState::spawn と同じ ((盤面の幅 - 4) / 2, 0) とする]
// }
std::optional<ScoredPlacement> choose_placement(const Board& board, PieceType piece,
                                                const std::vector<PieceType>& lookahead, const BoardWeights& weights,
                                                const SearchProfile& profile) {
    if (profile.search_depth >= 2) {
        return best_placement_lookahead(board, piece, lookahead, weights, profile.search_depth,
                                        profile.lookahead_discount);
    }
    // 深さ1は現在のミノだけで選び、出発点は GameState::spawn と同じ位置にする。
    const int spawn_x = (board.width() - 4) / 2;
    const int spawn_y = 0;
    return best_placement_reachable(board, piece, spawn_x, spawn_y, weights);
}

} // namespace

/*
{
  "責務": { "decide_cpu_with_hold": "decide_cpu に保有ミノとホール可否を加え、ホールドした方が良い時だけ hold を真にする" },
  "処理": [
    "強さから探索プロファイルを得て、その探索の深さを検査する",
    "状況から攻守モードを選び、基礎の重みをそのモードの倍率で調整する",
    "現在のミノの最良の配置を選ぶ（従来の decide_cpu と同じ）",
    "ホール不可、強さが Easy、現在のミノに配置候補が無い、のいずれかなら hold を偽のまま返す",
    "入れ替え後のミノを決める。保有があれば held、保有が空なら next[0]（先読みは next[1..]）",
    "入れ替え後のミノの最良の配置を同じ重みで選ぶ。候補が無ければ hold を偽のまま返す",
    "入れ替え後の評価が現在のミノの評価より大きい時だけ hold を真にし、配置を入れ替え後のものにする。同点は現在のミノを置く"
  ],
  "引数": {
    "board": "配置先の盤面。変更しない",
    "current": "操作中のミノの種類",
    "next": "先読みに使う次のミノの列（先頭から順に使う）",
    "base_weights": "攻守モードの倍率を掛ける前の盤面評価の重み",
    "strength": "CPUの強さの段階",
    "situation": "攻守の切替判定に使う盤面と妨害の状態",
    "hold_context": "保有ミノ（held）とホール可否（can_hold）をまとめた HoldContext"
  },
  "戻り値": { "decision": "配置・攻守モード・モードの重み・行動間隔・hold をまとめた決定" },
  "副作用": { "なし": "board・base_weights・situation・next を変更せず、外部状態も変更しない" },
  "エラー": {
    "std::invalid_argument": "探索の深さが1未満の場合（現行の定義では発生しない防御的な検査）",
    "伝播": "未知のミノ種別などで探索関数から std::invalid_argument が伝播する"
  },
  "補足": [
    "規則の仮定（設計文書の未決の点について保守的に既定を定めた）: 閾値は0（差が正なら切替）、強さ Easy ではホールドしない、現在のミノに配置が無い時はホールドしない",
    "hold が真の時の placement は入れ替え後のミノの配置であり、hold が偽の時は従来どおり現在のミノの配置",
    "行動間隔は search_profile_for の値をそのまま返す"
  ]
}
*/
CpuDecision decide_cpu_with_hold(const Board& board, PieceType current, const std::vector<PieceType>& next,
                                 const BoardWeights& base_weights, CpuStrength strength,
                                 const VersusModeInput& situation, const HoldContext& hold_context) {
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

    // 現在のミノの最良の配置を選ぶ。
    decision.placement = choose_placement(board, current, next, scaled_weights, profile);

    // ホールドできない、Easy、現在のミノに配置が無い時は、保守的にホールドを使わない。
    if (!hold_context.can_hold || strength == CpuStrength::Easy || !decision.placement) {
        return decision;
    }

    // 入れ替え後に操作するミノと、その先読みの列を決める。保有が空なら next[0] が出て next[1..] を先読みに使う。
    PieceType swapped = current;
    std::vector<PieceType> swapped_next{};
    if (hold_context.held) {
        swapped = *hold_context.held;
        swapped_next = next;
    } else {
        // 保有が空で次のミノも無い時は入れ替え後のミノが無いため、ホールドしない。
        if (next.empty()) {
            return decision;
        }
        swapped = next.front();
        swapped_next.assign(next.begin() + 1, next.end());
    }

    // 入れ替え後のミノの最良の配置を同じ重みで選ぶ。候補が無ければホールドしない。
    const std::optional<ScoredPlacement> swapped_placement =
        choose_placement(board, swapped, swapped_next, scaled_weights, profile);
    if (!swapped_placement) {
        return decision;
    }

    // 入れ替え後の評価が現在のミノより大きい時だけホールドする。同点は現在のミノを置く。
    if (swapped_placement->score > decision.placement->score) {
        decision.placement = swapped_placement;
        decision.hold = true;
    }
    return decision;
}

// ホールド不可として判断すれば、従来どおり hold は偽のまま現在のミノの配置を返す。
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
    "保有ミノ情報を持たないため、HoldContext{}（保有なし・ホール不可）を指定した decide_cpu と同じ結果になり、hold は常に偽"
  ]
}
*/
CpuDecision decide_cpu(const Board& board, PieceType current, const std::vector<PieceType>& next,
                       const BoardWeights& base_weights, CpuStrength strength, const VersusModeInput& situation) {
    return decide_cpu_with_hold(board, current, next, base_weights, strength, situation, HoldContext{});
}

// ホールを選べる版。判断は decide_cpu_with_hold に委譲し、戻り値をそのまま返す。
/*
{
  "責務": { "decide_cpu": "保有ミノとホール可否を受け取り、decide_cpu_with_hold へ委譲して CPU の1回分の決定を返す（ホールを選べる版）" },
  "処理": [
    "hold_context を decide_cpu_with_hold へそのまま渡す",
    "戻り値の決定をそのまま返す（hold が真なら配置は入れ替え後のミノのもの）"
  ],
  "引数": {
    "board": "配置先の盤面。変更しない",
    "current": "操作中のミノの種類",
    "next": "先読みに使う次のミノの列（先頭から順に使う）",
    "base_weights": "攻守モードの倍率を掛ける前の盤面評価の重み",
    "strength": "CPUの強さの段階",
    "situation": "攻守の切替判定に使う盤面と妨害の状態",
    "hold_context": "保有ミノ（held）とホール可否（can_hold）をまとめた HoldContext"
  },
  "戻り値": { "decision": "配置・攻守モード・モードの重み・行動間隔・hold をまとめた決定" },
  "副作用": { "なし": "board・base_weights・situation・next を変更せず、外部状態も変更しない" },
  "エラー": {
    "std::invalid_argument": "decide_cpu_with_hold から伝播する（探索の深さが不正、未知のミノ種別など）"
  },
  "補足": [
    "既存の6引数版は HoldContext{} を使うため、この版で hold_context を渡した時だけホールが選ばれ得る",
    "判断規則は decide_cpu_with_hold の定義に従う"
  ]
}
*/
CpuDecision decide_cpu(const Board& board, PieceType current, const std::vector<PieceType>& next,
                       const BoardWeights& base_weights, CpuStrength strength, const VersusModeInput& situation,
                       const HoldContext& hold_context) {
    return decide_cpu_with_hold(board, current, next, base_weights, strength, situation, hold_context);
}

} // namespace kadoka::tetris
