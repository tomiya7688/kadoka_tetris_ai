#pragma once

#include "kadoka/tetris/board.hpp"
#include "kadoka/tetris/board_evaluator.hpp"
#include "kadoka/tetris/cpu_search.hpp"
#include "kadoka/tetris/tetromino.hpp"

#include <optional>
#include <vector>

namespace kadoka::tetris {

// {
//   責務: [best_placement_lookahead: 現在のミノの配置候補ごとに、消去後の盤面の評価点へ先読みの加点を足し、最良の配置を選ぶ純関数]
//   処理: [1: 出発点 ((盤面の幅 - 4) / 2, 0) から enumerate_reachable_placements で現在のミノの到達可能な候補を得る 2: 候補ごとに消去後の盤面をscore_boardで評価して基礎点とする 3: 実効の深さ min(depth, 1 + next.size()) が2以上なら、その盤面に対して next[0] から再帰的に先読みし（次のミノの候補はハードドロップ）、最良の評価点に lookahead_discount を掛けて加える 4: 評価点が厳密に高い候補だけで最良を更新する]
//   引数: [board: 配置先の盤面。変更しない current: 操作中ミノの種類 next: 先読みする次のミノの列（先頭から順に使う） weights: 盤面評価の重み depth: 探索の深さ（1以上） lookahead_discount: 先読みの評価点に掛ける割引率]
//   戻り値: [評価点が最も高い候補と評価点の組。置ける候補が無ければstd::nullopt]
//   副作用: [なし。boardは変更せず、評価用の盤面はコピーで作る]
//   エラー: [depthが0以下ならstd::invalid_argumentを送出する。currentや next の値が未知なら enumerate_hard_drop_placements から std::invalid_argument が伝播する]
//   補足: [根の候補は到達可能配置のため、depth=1、またはnextが空のときは best_placement_reachable と同じ候補と評価点を返す。同点では列挙順で先頭の候補を残す。先読みの途中で次のミノを置けない盤面に当たった場合は、旧Python版に合わせて -1000000.0 を先読みの値とする。ホールドは扱わない]
// }
[[nodiscard]] std::optional<ScoredPlacement> best_placement_lookahead(const Board& board, PieceType current,
                                                                      const std::vector<PieceType>& next,
                                                                      const BoardWeights& weights, int depth,
                                                                      double lookahead_discount);

} // namespace kadoka::tetris
