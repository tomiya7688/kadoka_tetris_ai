#pragma once

#include "kadoka/tetris/benchmark_metrics.hpp"
#include "kadoka/tetris/board_evaluator.hpp"
#include "kadoka/tetris/search_profile.hpp"

#include <cstdint>

namespace kadoka::tetris::runtime {

/*
{
  "責務": { "BenchmarkGameResult": "1ゲームのベンチマーク結果（置いた数・消した行数・終了状態・最終の盤面指標）を保持する" },
  "フィールド": {
    "placements": "置いたミノの数（ロックした回数）",
    "lines": "消した行数の合計",
    "game_over": "ゲームオーバーで終了したか（置ける候補が無い場合を含む）",
    "reached_piece_limit": "置いた数が最大ピース数に達したか",
    "final_metrics": "終了時点の可視盤面の指標（BoardMetrics）"
  },
  "副作用": { "なし": "値を保持するだけで外部状態を変更しない" },
  "補足": ["値型の集約構造体として扱う", "game_over と reached_piece_limit は同時に真になりうる（最後の1手でゲームオーバーになった場合）"]
}
*/
struct BenchmarkGameResult {
    int placements{0};
    int lines{0};
    bool game_over{false};
    bool reached_piece_limit{false};
    BoardMetrics final_metrics{};
};

/*
{
  "責務": { "run_benchmark_game": "1ゲームを固定シードと強さで、最大ピース数まで決定的に進めて結果を返す" },
  "処理": [
    "max_pieces が1未満なら拒否する",
    "プレイヤー0を自分（seed）、プレイヤー1を相手（seed + 1000）として VersusSession で対にする",
    "自分がゲームオーバーでなく配置数が max_pieces 未満の間、次を繰り返す",
    "自分の CPU が1手進める。置ける候補が無ければゲームオーバーとして終了する",
    "相手が生存していれば、相手の CPU も1手進める（相手の攻撃は VersusSession が自分の保留おじゃまへ積む）",
    "VersusSession::advance でロックを集計し、保留おじゃまを適用する",
    "終了時に消去行数と盤面指標を結果へ詰める"
  ],
  "引数": {
    "seed": "ミノ列を決める乱数の seed。同じ値なら同じ結果になる。相手と保留おじゃまの穴列にも派生して使う",
    "strength": "CPUの強さの段階（自分と相手で同じ強さ）",
    "max_pieces": "置くミノ数の上限。1以上",
    "weights": "盤面評価に使う重み（BoardWeights）。省略時は BoardWeights の既定値を使う。自分と相手の両方に同じ重みを使う"
  },
  "戻り値": { "result": "1ゲームのベンチマーク結果（BenchmarkGameResult）" },
  "副作用": { "なし": "外部状態を変更しない。ゲーム状態は関数内部に閉じる" },
  "エラー": {
    "std::invalid_argument": "max_pieces が0以下の場合",
    "伝播": "decide_cpu・cpu_decision_to_commands から std::invalid_argument が伝播する場合がある"
  },
  "補足": [
    "盤面は GameState の既定（幅10・可視20行・隠し2行・NEXT 5個）を使う。評価の重みは weights を使う（省略時は既定値）",
    "攻守の判定に使う状況は、自分の列高・受けるおじゃま量と、相手の列高・相手に届くおじゃま量を入れる",
    "相手は同じ強さの CPU を別シードで動かし、その攻撃量を受けるおじゃまとして自分へ渡す",
    "ホールドは扱わない",
    "同じ入力には常に同じ結果を返す"
  ]
}
*/
[[nodiscard]] BenchmarkGameResult run_benchmark_game(std::uint64_t seed, CpuStrength strength, int max_pieces,
                                                     const BoardWeights& weights = BoardWeights{});

} // namespace kadoka::tetris::runtime
