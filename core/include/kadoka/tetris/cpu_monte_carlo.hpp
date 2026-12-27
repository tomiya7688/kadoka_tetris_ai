#pragma once

#include "kadoka/tetris/board.hpp"
#include "kadoka/tetris/board_evaluator.hpp"
#include "kadoka/tetris/cpu_search.hpp"
#include "kadoka/tetris/tetromino.hpp"

#include <cstdint>
#include <optional>
#include <vector>

namespace kadoka::tetris {

// {
//   責務: [MonteCarloSettings: モンテカルロ探索のロールアウト数・幅・先読み・seed・割引率を保持する]
//   フィールド: [rollouts: ロールアウト数（1から10000） rollout_width: ロールアウトで選ぶ上位候補の幅（1以上） max_visible_future: 先読みする次のミノの数の上限（0以上） seed: 乱数のroot seed discount: 割引率（0以上1以下）]
//   処理: [best_placement_monte_carloの引数として、探索の設定を一度に渡す]
//   補足: [範囲の検証はbest_placement_monte_carloが行う。違反時はstd::invalid_argumentを送出する]
// }
struct MonteCarloSettings {
    int rollouts{8};
    int rollout_width{2};
    int max_visible_future{3};
    std::uint64_t seed{0};
    double discount{0.5};
};

// {
//   責務: [best_placement_monte_carlo: 操作中ミノの配置候補ごとに、即時点と乱択のロールアウトの平均で評価し、最良の配置を選ぶ純関数]
//   処理: [1: settingsの範囲を検証する 2: 出発点 ((盤面の幅 - 4) / 2, 0) から enumerate_reachable_placements で根の候補を得る 3: 候補ごとに消去後の盤面の評価点（score_board と消去行数の加点）を即時点とする 4: 候補ごとに rollouts 回のロールアウトを行う。各段は先読みの次のミノの候補を評価の降順に並べ、先頭 rollout_width 個から seed 付きの乱数で1個選び、盤面を進める。候補が無い段は打ち切りの罰点を与える 5: 候補の評価点を「即時点 + discount × ロールアウトの平均」とし、厳密に高い候補だけで最良を更新する]
//   引数: [board: 配置先の盤面。変更しない current: 操作中ミノの種類 next: 先頭から順に並べた次のミノの列。先頭 min(max_visible_future, next.size()) 個だけを先読みに使う weights: 盤面評価の重み settings: モンテカルロ探索の設定]
//   戻り値: [評価点が最も高い候補と評価点の組。置ける候補が無ければstd::nullopt。同点なら列挙順で先に得た候補を残す]
//   副作用: [なし。boardは変更せず、評価用の盤面はコピーで作る。乱数は settings.seed から導出するため、同じ引数には常に同じ結果を返す]
//   エラー: [settingsの範囲違反（rollouts が 1 から 10000 の外、rollout_width が 1 未満、max_visible_future が負、discount が 0 から 1 の外または非有限）は、項目名を含むstd::invalid_argumentを送出する。currentが未知の値なら、列挙関数からstd::invalid_argumentが伝播する]
//   補足: [旧Pythonの MonteCarloPlanner の契約（同じ seed と入力で同じ手、先読みの上限、rollouts=0 の拒否）を移す。乱数列と数値は旧版と一致しない。ロールアウトの段ごとの報酬は discount^段 で割り引く。初版はHoldを扱わない。出発点の行は best_placement_lookahead と同じ0とし、旧版の spawn_y は未確認である。同点の順序は列挙順に従うが、旧版の順序との一致は未確認である]
// }
[[nodiscard]] std::optional<ScoredPlacement> best_placement_monte_carlo(const Board& board, PieceType current,
                                                                        const std::vector<PieceType>& next,
                                                                        const BoardWeights& weights,
                                                                        const MonteCarloSettings& settings);

}  // namespace kadoka::tetris
