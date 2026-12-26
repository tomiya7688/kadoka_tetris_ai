#pragma once

#include "kadoka/tetris/board.hpp"
#include "kadoka/tetris/board_evaluator.hpp"
#include "kadoka/tetris/cpu_search.hpp"
#include "kadoka/tetris/search_profile.hpp"
#include "kadoka/tetris/tetromino.hpp"
#include "kadoka/tetris/versus_mode.hpp"

#include <optional>
#include <vector>

namespace kadoka::tetris {

/*
{
  "責務": { "CpuDecision": "CPUが1回の決定で得た配置・攻守モード・重み・行動間隔をまとめて保持する" },
  "フィールド": {
    "placement": "選ばれた配置候補と評価点。置ける候補が無ければ空",
    "mode": "状況から選ばれた攻守モード",
    "mode_weights": "攻守モードに対応する攻撃と準備の重み",
    "action_interval_ticks": "CPUが次の行動を決めるまでのtick数",
    "hold": "真ならホールドを使う指示。既定は偽（ホールドを使わない）。現行の decide_cpu は常に偽を返す"
  },
  "副作用": { "なし": "値を保持するだけで外部状態を変更しない" },
  "補足": ["decide_cpu の戻り値として使う単純な集約構造体", "hold を追加しても既存の値の意味は変わらない（既定値は偽）"]
}
*/
struct CpuDecision {
    std::optional<ScoredPlacement> placement{};
    VersusMode mode{VersusMode::Neutral};
    ModeWeights mode_weights{};
    int action_interval_ticks{0};
    // ホールドを使う指示。既定は偽（ホールドを使わない）。
    bool hold{false};
};

/*
{
  "責務": { "HoldContext": "CPUのホール判断に使う入力（保有ミノとホール可否）をまとめて保持する" },
  "フィールド": {
    "held": "保有中のミノ。空なら保有なし",
    "can_hold": "今のミノでホールドできるか（GameState::hold_used の否定）"
  },
  "副作用": { "なし": "値を保持するだけで外部状態を変更しない" },
  "補足": [
    "既定値は保有なし・ホール不可で、その場合の判断は従来の decide_cpu と同じになる",
    "ホールの規則の入力として decide_cpu_with_hold に渡す"
  ]
}
*/
struct HoldContext {
    // 保有中のミノ。空なら保有なし。
    std::optional<PieceType> held{};
    // 今のミノでホールドできるか（GameState::hold_used の否定）。
    bool can_hold{false};
};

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
    "規則の仮定: 閾値は0（差が正なら切替）、強さ Easy ではホールドしない、現在のミノに配置が無い時はホールドしない",
    "hold が真の時の placement は入れ替え後のミノの配置であり、hold が偽の時は従来どおり現在のミノの配置",
    "行動間隔は search_profile_for の値をそのまま返す"
  ]
}
*/
[[nodiscard]] CpuDecision decide_cpu_with_hold(const Board& board, PieceType current,
                                               const std::vector<PieceType>& next, const BoardWeights& base_weights,
                                               CpuStrength strength, const VersusModeInput& situation,
                                               const HoldContext& hold_context);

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
[[nodiscard]] CpuDecision decide_cpu(const Board& board, PieceType current, const std::vector<PieceType>& next,
                                     const BoardWeights& base_weights, CpuStrength strength,
                                     const VersusModeInput& situation);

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
[[nodiscard]] CpuDecision decide_cpu(const Board& board, PieceType current, const std::vector<PieceType>& next,
                                     const BoardWeights& base_weights, CpuStrength strength,
                                     const VersusModeInput& situation, const HoldContext& hold_context);

} // namespace kadoka::tetris
