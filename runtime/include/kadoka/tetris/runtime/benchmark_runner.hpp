#pragma once

#include "kadoka/tetris/benchmark_metrics.hpp"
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
    "GameState を seed で作り、ゲームオーバーでなく配置数が max_pieces 未満の間は繰り返す",
    "盤面の指標から自分の列高を求め、decide_cpu で1回分の決定を得る",
    "決定に配置が無ければ、ゲームオーバーとして終了する",
    "cpu_decision_to_commands で指令列へ変換し、順に GameState へ適用する（HardDrop で置いてロックする）",
    "行動間隔ごとに tick を進める",
    "ロック後の状態でゲームオーバーを判定し、消去行数と終了時の盤面指標を結果へ詰める"
  ],
  "引数": {
    "seed": "ミノ列を決める乱数の seed。同じ値なら同じ結果になる",
    "strength": "CPUの強さの段階",
    "max_pieces": "置くミノ数の上限。1以上"
  },
  "戻り値": { "result": "1ゲームのベンチマーク結果（BenchmarkGameResult）" },
  "副作用": { "なし": "外部状態を変更しない。ゲーム状態は関数内部に閉じる" },
  "エラー": {
    "std::invalid_argument": "max_pieces が0以下の場合",
    "伝播": "decide_cpu・cpu_decision_to_commands から std::invalid_argument が伝播する場合がある"
  },
  "補足": [
    "盤面は GameState の既定（幅10・可視20行・隠し2行・NEXT 5個）、評価の重みは BoardWeights の既定値を使う",
    "攻守の判定に使う状況は、自分の列高のみを入れ、妨害と相手の盤面は0とする",
    "ホールドは扱わない",
    "同じ入力には常に同じ結果を返す"
  ]
}
*/
[[nodiscard]] BenchmarkGameResult run_benchmark_game(std::uint64_t seed, CpuStrength strength, int max_pieces);

} // namespace kadoka::tetris::runtime
