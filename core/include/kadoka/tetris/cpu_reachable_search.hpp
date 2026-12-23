#pragma once

#include "kadoka/tetris/board.hpp"
#include "kadoka/tetris/board_evaluator.hpp"
#include "kadoka/tetris/cpu_search.hpp"
#include "kadoka/tetris/tetromino.hpp"

#include <optional>

namespace kadoka::tetris {

// {
//   責務: [best_placement_reachable: 出発点から到達できる配置候補ごとに消去後の盤面の評価点を求め、最良の配置を選ぶ純関数]
//   処理: [1: enumerate_reachable_placementsで到達可能な候補を得る 2: 候補ごとに盤面のコピーへミノを固定し、clear_full_rowsで消去した後の盤面をscore_boardで評価する 3: 評価点が最も高い候補を返す。同点なら列挙順で先頭の候補を残す]
//   引数: [board: 配置先の盤面。変更しない kind: 操作中ミノの種類 spawn_x: 出発点の基準列 spawn_y: 出発点の基準行（隠し行を含む上端を0とする） weights: 盤面評価に使う重み]
//   戻り値: [評価点が最も高い候補と評価点の組。到達できる候補が無ければstd::nullopt]
//   副作用: [なし。boardは変更せず、評価用の盤面はコピーで作る]
//   エラー: [kindが未知の値なら、enumerate_reachable_placementsからstd::invalid_argumentが伝播する]
//   補足: [候補の列挙順は enumerate_reachable_placements の (x, y, rotation) の昇順に従う。戻り値のplacementは列挙された PlacementCandidate をそのまま入れる。ハードドロップ版の best_placement と異なり、横移動と回転キックで到達できる配置だけを対象にする]
// }
[[nodiscard]] std::optional<ScoredPlacement> best_placement_reachable(const Board& board, PieceType kind,
                                                                      int spawn_x, int spawn_y,
                                                                      const BoardWeights& weights);

}  // namespace kadoka::tetris
