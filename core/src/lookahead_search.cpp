#include "kadoka/tetris/lookahead_search.hpp"

#include "kadoka/tetris/active_piece.hpp"
#include "kadoka/tetris/board_scoring.hpp"
#include "kadoka/tetris/placement_search.hpp"
#include "kadoka/tetris/reachable_placement.hpp"

#include <algorithm>
#include <cstddef>
#include <stdexcept>
#include <vector>

namespace kadoka::tetris {

namespace {

// 旧Python版が、次のミノを置けない盤面に対して使う評価値（加点を大きく下げる）。
constexpr double kNoPlacementValue = -1000000.0;

// {
//   責務: [place_and_clear: 候補の位置にミノを固定し、行を消去した後の盤面を作る]
//   処理: [1: 盤面のコピーを作る 2: ActivePieceの形からTetrominoを作り候補の基準座標へ固定する 3: clear_full_rowsで満杯の行を消去する]
//   引数: [board: 元の盤面（変更しない） kind: ミノの種類 candidate: 配置候補]
//   戻り値: [消去後の盤面のコピー]
//   副作用: [なし。元の盤面は変更しない]
//   エラー: [候補の位置に配置できなければBoard::lockからstd::invalid_argumentが伝播する]
// }
Board place_and_clear(const Board& board, PieceType kind, const PlacementCandidate& candidate) {
    const ActivePiece piece{kind, candidate.x, candidate.y, candidate.rotation};
    const Tetromino tetromino{kind, piece.cells()};
    const Position origin{candidate.x, candidate.y};

    Board after = board;
    after.lock(tetromino, origin);
    static_cast<void>(after.clear_full_rows());
    return after;
}

// {
//   責務: [best_future_value: 次のミノ next[index] の最良の先読み評価点を、再帰的に求める]
//   処理: [1: next[index] を出発点 ((盤面の幅 - 4) / 2, 0) から到達可能な配置候補を列挙し、無ければ旧版の値 -1000000.0 を返す 2: 候補ごとに消去後の盤面を評価し、depthが2以上でnextが残るなら再帰の値に割引率を掛けて加える 3: 最良の評価点を返す]
//   引数: [board: 先読みの起点となる盤面（変更しない） next: 先読みするミノの列 index: next内の現在位置 depth: 残りの探索の深さ（1以上） weights: 盤面評価の重み lookahead_discount: 割引率]
//   戻り値: [next[index]を置いた後の最良の評価点（割引込み）]
//   副作用: [なし]
//   エラー: [配置や評価で std::invalid_argument が伝播することがある]
//   補足: [次のミノの候補も根と同じく到達可能配置（enumerate_reachable_placements）にそろえる。呼び出し元が index < next.size() かつ depth >= 1 を保証する]
// }
double best_future_value(const Board& board, const std::vector<PieceType>& next, std::size_t index, int depth,
                         const BoardWeights& weights, double lookahead_discount) {
    const PieceType kind = next[index];
    // 次のミノの出発点も GameState::spawn と同じ位置にする。
    const int spawn_x = (board.width() - 4) / 2;
    const int spawn_y = 0;
    const std::vector<PlacementCandidate> candidates = enumerate_reachable_placements(board, kind, spawn_x, spawn_y);
    if (candidates.empty()) {
        return kNoPlacementValue;
    }

    bool has_best = false;
    double best = 0.0;
    for (const PlacementCandidate& candidate : candidates) {
        const Board after = place_and_clear(board, kind, candidate);
        double value = score_board(after, weights);
        // 深さが残り、次のミノも残っているときだけ、さらに先読みして加点する。
        if (depth > 1 && index + 1 < next.size()) {
            value +=
                lookahead_discount * best_future_value(after, next, index + 1, depth - 1, weights, lookahead_discount);
        }
        if (!has_best || value > best) {
            best = value;
            has_best = true;
        }
    }
    return best;
}

} // namespace

// {
//   責務: [best_placement_lookahead: 現在のミノの配置候補ごとに、先読みの加点を含めた評価点で最良の配置を選ぶ]
//   処理: [1: 深さを検査し、実効の深さ min(depth, 1 + next.size()) を求める 2: 出発点 ((盤面の幅 - 4) / 2, 0) から到達可能な根の候補を列挙する 3: 候補ごとに消去後の盤面の評価点を基礎点にする 4: 実効の深さが2以上なら、next[0] からの先読みの最良値に割引率を掛けて加える 5: 評価点が厳密に高い候補だけで最良を更新する]
//   引数: [board: 配置先の盤面（変更しない） current: 操作中ミノの種類 next: 先読みする次のミノの列 weights: 盤面評価の重み depth: 探索の深さ（1以上） lookahead_discount: 先読みの評価点に掛ける割引率]
//   戻り値: [最良候補と評価点の組。置ける候補が無ければstd::nullopt]
//   副作用: [なし]
//   エラー: [depthが0以下ならstd::invalid_argumentを送出する。未知のミノ種類はenumerate_reachable_placementsから伝播する]
//   補足: [根の候補は横移動と回転キックで到達できる配置（enumerate_reachable_placements）。次のミノの候補も到達可能配置（同じ出発点から列挙）。depth=1またはnextが空のときは best_placement_reachable と同じ結果になる。出発点は GameState::spawn と同じ ((盤面の幅 - 4) / 2, 0)。旧Python版 visible_placement_planner.py の choose と _best_future_score の式に合わせている。ホールドは扱わない]
// }
std::optional<ScoredPlacement> best_placement_lookahead(const Board& board, PieceType current,
                                                        const std::vector<PieceType>& next, const BoardWeights& weights,
                                                        int depth, double lookahead_discount) {
    if (depth < 1) {
        throw std::invalid_argument("depth must be at least 1");
    }

    // 旧版と同じく、先読みできるミノの数で深さを頭打ちにする。
    const std::size_t effective_depth = std::min(static_cast<std::size_t>(depth), 1 + next.size());

    // 出発点は GameState::spawn と同じ位置にし、根の候補は到達可能な配置だけにする。
    const int spawn_x = (board.width() - 4) / 2;
    const int spawn_y = 0;
    const std::vector<PlacementCandidate> candidates = enumerate_reachable_placements(board, current, spawn_x, spawn_y);

    std::optional<ScoredPlacement> best;
    for (const PlacementCandidate& candidate : candidates) {
        // 元の盤面を変えないため、候補ごとに消去後の盤面のコピーを使う。
        const Board after = place_and_clear(board, current, candidate);

        double score = score_board(after, weights);
        // 実効の深さが2以上のときは next が1つ以上あるため、次のミノで先読みする。
        if (effective_depth > 1) {
            score += lookahead_discount * best_future_value(after, next, 0, static_cast<int>(effective_depth) - 1,
                                                            weights, lookahead_discount);
        }

        // 同点では先に列挙された候補を残すため、厳密に高い場合だけ更新する。
        if (!best.has_value() || score > best->score) {
            best = ScoredPlacement{candidate, score};
        }
    }

    return best;
}

} // namespace kadoka::tetris
