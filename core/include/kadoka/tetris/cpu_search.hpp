#pragma once

#include "kadoka/tetris/board.hpp"
#include "kadoka/tetris/board_evaluator.hpp"
#include "kadoka/tetris/placement_search.hpp"
#include "kadoka/tetris/tetromino.hpp"

#include <optional>

namespace kadoka::tetris {

// {
//   責務: [ScoredPlacement: 配置候補と、その候補を置いて消去した後の盤面の評価点の組を保持する]
//   フィールド: [placement: 評価した配置候補 score: 消去後の盤面を score_board で評価した点数（大きいほど望ましい）]
//   処理: [best_placementの戻り値として、選ばれた候補と評価点を呼び出し元へ渡す]
// }
struct ScoredPlacement {
    PlacementCandidate placement{};
    double score{};
};

// {
//   責務: [best_placement: 指定ミノの配置候補ごとに消去後の盤面の評価点を求め、最良の配置を選ぶ純関数]
//   処理: [1: enumerate_hard_drop_placementsで候補を得る 2: 候補ごとに盤面のコピーへミノを固定し、clear_full_rowsで消去した後の盤面をscore_boardで評価する 3: 評価点が最も高い候補を返す。同点なら列挙順で先頭の候補を残す]
//   引数: [board: 配置先の盤面。変更しない kind: 操作中ミノの種類 weights: 盤面評価に使う重み]
//   戻り値: [評価点が最も高い候補と評価点の組。置ける候補が無ければstd::nullopt]
//   副作用: [なし。boardは変更せず、評価用の盤面はコピーで作る]
//   エラー: [kindが未知の値なら、enumerate_hard_drop_placementsやActivePiece::cellsからstd::invalid_argumentが伝播する]
//   補足: [評価は消去後の盤面に対して行うため、消去行数は score_board の評価には反映されない。候補の列挙順は enumerate_hard_drop_placements の (rotation, x) 順に従う]
// }
[[nodiscard]] std::optional<ScoredPlacement> best_placement(const Board& board, PieceType kind,
                                                            const BoardWeights& weights);

}  // namespace kadoka::tetris
