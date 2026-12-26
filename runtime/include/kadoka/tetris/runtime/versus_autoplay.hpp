#pragma once

#include "kadoka/tetris/search_profile.hpp"

#include <array>
#include <cstdint>
#include <optional>

namespace kadoka::tetris::runtime {

/*
{
  "責務": { "VersusAutoplayResult": "2プレイヤー自動対戦1局の結果（勝者・総ピース数・各プレイヤーの攻撃量の合計）を保持する" },
  "フィールド": {
    "winner": "勝者のプレイヤー番号（0 または 1）。引き分けなら empty",
    "total_pieces": "両プレイヤーが置いたミノ数の合計",
    "outgoing_attack": "プレイヤーごとに送った攻撃量の合計。添字はプレイヤー番号"
  },
  "副作用": { "なし": "値を保持するだけで外部状態を変更しない" },
  "補足": [
    "引き分けは、上限ピース数に達して両者生存、または両者が同時に敗北した場合",
    "同じ入力には常に同じ結果になる"
  ]
}
*/
struct VersusAutoplayResult {
    std::optional<int> winner{};
    int total_pieces{0};
    std::array<int, 2> outgoing_attack{};
};

/*
{
  "責務": { "decide_versus_winner": "両プレイヤーの敗北状態から勝者を決める純関数" },
  "処理": [
    "両者が敗北、または両者が生存なら引き分けとして empty を返す",
    "片方だけが敗北した時は、もう片方のプレイヤー番号を返す"
  ],
  "引数": {
    "lost0": "プレイヤー0が敗北（ゲームオーバー、または置ける候補が無い）したか",
    "lost1": "プレイヤー1が敗北したか"
  },
  "戻り値": { "winner": "勝者のプレイヤー番号。引き分けなら empty" },
  "副作用": { "なし": "状態を持たず、引数だけから求める" },
  "エラー": { "なし": "例外を送出しない" },
  "補足": ["上限ピース数に達した時の判定は呼び出し側が行い、両者生存として渡す"]
}
*/
[[nodiscard]] std::optional<int> decide_versus_winner(bool lost0, bool lost1) noexcept;

/*
{
  "責務": { "run_versus_autoplay": "2プレイヤーを同じ強さのCPUで自動対戦させ、勝者・総ピース数・攻撃量の合計を返す純関数" },
  "処理": [
    "max_pieces が1未満なら拒否する",
    "プレイヤー0を seed、プレイヤー1を seed + 1000 の GameState として VersusSession で対にする",
    "両者が生存し、総ピース数が max_pieces 未満の間、次を繰り返す",
    "生存しているプレイヤーごとに、CPU の1手を進める（置ける候補が無ければ敗北とする）",
    "VersusSession::advance でロックを集計し、保留おじゃまを適用する",
    "敗北状態から decide_versus_winner で勝者を決める",
    "勝者・両者の攻撃量の合計・総ピース数を結果へ詰める"
  ],
  "引数": {
    "seed": "ミノ列と穴列を決める乱数の seed。同じ値なら同じ結果になる",
    "strength": "CPUの強さの段階（両プレイヤーで同じ強さ）",
    "max_pieces": "両プレイヤーの総ピース数の上限。1以上"
  },
  "戻り値": { "result": "対戦1局の結果（VersusAutoplayResult）" },
  "副作用": { "なし": "外部状態を変更しない。ゲーム状態は関数内部に閉じる" },
  "エラー": {
    "std::invalid_argument": "max_pieces が0以下の場合",
    "伝播": "decide_cpu・cpu_decision_to_commands から std::invalid_argument が伝播する場合がある"
  },
  "補足": [
    "盤面は GameState の既定、評価の重みは BoardWeights の既定値を使う",
    "ホールドは扱わない",
    "総ピース数が上限に達した時点で、残りのプレイヤーは手を進めない（総ピース数は上限を超えない）",
    "同じ入力には常に同じ結果を返す"
  ]
}
*/
[[nodiscard]] VersusAutoplayResult run_versus_autoplay(std::uint64_t seed, CpuStrength strength, int max_pieces);

} // namespace kadoka::tetris::runtime
