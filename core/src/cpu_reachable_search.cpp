#include "kadoka/tetris/cpu_reachable_search.hpp"

#include "kadoka/tetris/active_piece.hpp"
#include "kadoka/tetris/board_scoring.hpp"
#include "kadoka/tetris/reachable_placement.hpp"

#include <vector>

namespace kadoka::tetris {

// {
//   責務: [best_placement_reachable: 到達可能な配置候補ごとに消去後の盤面を評価し、評価点が最も高い配置を選ぶ]
//   処理: [1: enumerate_reachable_placementsで候補を列挙する 2: 候補ごとに盤面のコピーへミノを固定して行を消去し、score_boardで評価する 3: 評価点が厳密に高いときだけ最良を更新する]
//   引数: [board: 配置先の盤面（変更しない） kind: 操作中ミノの種類 spawn_x: 出発点の基準列 spawn_y: 出発点の基準行 weights: 盤面評価の重み]
//   戻り値: [最良候補と評価点。候補が無ければstd::nullopt]
//   副作用: [なし。評価用の盤面はコピーで作る]
//   エラー: [kindが未知の値ならstd::invalid_argumentが伝播する]
//   補足: [同点では列挙順で先に得た候補を残すため、厳密に高い場合だけ更新する]
// }
std::optional<ScoredPlacement> best_placement_reachable(const Board& board, PieceType kind, int spawn_x,
                                                        int spawn_y, const BoardWeights& weights) {
    const std::vector<PlacementCandidate> candidates =
        enumerate_reachable_placements(board, kind, spawn_x, spawn_y);

    std::optional<ScoredPlacement> best;
    for (const PlacementCandidate& candidate : candidates) {
        // 元の盤面を変えないため、候補ごとに盤面のコピーを使う。
        const ActivePiece piece{kind, candidate.x, candidate.y, candidate.rotation};
        const Tetromino tetromino{kind, piece.cells()};
        const Position origin{candidate.x, candidate.y};

        Board after = board;
        after.lock(tetromino, origin);
        static_cast<void>(after.clear_full_rows());

        const double score = score_board(after, weights);
        // 同点では先に列挙された候補を残すため、厳密に高い場合だけ更新する。
        if (!best.has_value() || score > best->score) {
            best = ScoredPlacement{candidate, score};
        }
    }

    return best;
}

}  // namespace kadoka::tetris
