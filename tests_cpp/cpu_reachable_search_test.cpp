#include "kadoka/tetris/cpu_reachable_search.hpp"

#include "kadoka/tetris/active_piece.hpp"
#include "kadoka/tetris/board_scoring.hpp"
#include "kadoka/tetris/reachable_placement.hpp"

#include <algorithm>
#include <cassert>
#include <vector>

using namespace kadoka::tetris;

// {
//   責務: [score_after_clear: 候補を置いて消去した後の盤面の評価点を、テスト側で独立に求める]
//   処理: [盤面のコピーにミノを固定し、clear_full_rowsの後にscore_boardで評価する]
//   引数: [board: 元の盤面 kind: ミノの種類 candidate: 配置候補 weights: 評価の重み]
//   戻り値: [消去後の盤面の評価点]
// }
double score_after_clear(const Board& board, PieceType kind, const PlacementCandidate& candidate,
                         const BoardWeights& weights) {
    const ActivePiece piece{kind, candidate.x, candidate.y, candidate.rotation};
    const Tetromino tetromino{kind, piece.cells()};
    Board copy = board;
    copy.lock(tetromino, Position{candidate.x, candidate.y});
    static_cast<void>(copy.clear_full_rows());
    return score_board(copy, weights);
}

// {
//   責務: [main: best_placement_reachableの選択結果を、ハードドロップ版との比較・同点の扱い・盤面不変・候補なしの各観点で検証する]
//   処理: [1: 空盤面の全ミノで、ハードドロップ版の評価点以上であることを確認する 2: 選ばれた候補が列挙候補の最大評価点で、同点なら列挙順の先頭であることを確認する 3: 占有セルのある盤面で元の盤面が変わらないことを確認する 4: 置けない盤面でnulloptになることを確認する]
//   引数: [なし]
//   戻り値: [全assertが成立すれば0]
// }
int main() {
    const BoardWeights weights{};
    // 出発点は盤面の上端中央付近。隠し行2を含む上端が0。
    const int spawn_x = 3;
    const int spawn_y = 0;

    // 空盤面（幅10・表示20・隠し行2）。
    const Board empty(10, 20, 2);
    const PieceType kinds[] = {PieceType::I, PieceType::O, PieceType::T, PieceType::S,
                               PieceType::Z, PieceType::J, PieceType::L};

    // 空盤面では、どのミノもハードドロップ版の最良評価点以上の配置を選べること。
    for (const PieceType kind : kinds) {
        const std::optional<ScoredPlacement> reachable =
            best_placement_reachable(empty, kind, spawn_x, spawn_y, weights);
        const std::optional<ScoredPlacement> hard_drop = best_placement(empty, kind, weights);
        assert(reachable.has_value());
        assert(hard_drop.has_value());
        assert(reachable->score >= hard_drop->score);
    }

    // 選ばれた候補は、列挙された候補の中で最大の評価点を持つこと。
    // 同じ評価点の候補が複数ある場合は、列挙順で先頭の候補が選ばれること。
    const std::vector<PlacementCandidate> candidates =
        enumerate_reachable_placements(empty, PieceType::O, spawn_x, spawn_y);
    assert(!candidates.empty());

    const std::optional<ScoredPlacement> chosen =
        best_placement_reachable(empty, PieceType::O, spawn_x, spawn_y, weights);
    assert(chosen.has_value());

    bool found_first_tie = false;
    for (const PlacementCandidate& candidate : candidates) {
        const double score = score_after_clear(empty, PieceType::O, candidate, weights);
        assert(chosen->score >= score);
        if (!found_first_tie && score == chosen->score) {
            found_first_tie = true;
            assert(candidate == chosen->placement);
        }
    }
    assert(found_first_tie);
    // 戻り値の配置は列挙された候補そのものであること。
    assert(std::find(candidates.begin(), candidates.end(), chosen->placement) != candidates.end());
    assert(chosen->score == score_after_clear(empty, PieceType::O, chosen->placement, weights));

    // 占有セルのある盤面: 穴1つの行を下端へ追加し、元の盤面が変わらないこと。
    Board board(10, 20, 2);
    static_cast<void>(board.add_garbage({4}));
    const std::vector<Position> before = board.occupied_cells();
    const int width_before = board.width();
    const int height_before = board.height();

    const std::optional<ScoredPlacement> with_garbage =
        best_placement_reachable(board, PieceType::T, spawn_x, spawn_y, weights);
    assert(with_garbage.has_value());
    assert(board.occupied_cells() == before);
    assert(board.width() == width_before);
    assert(board.height() == height_before);

    // 置けない盤面: 2x2の盤面を全面埋めると、出発点に置けず候補が無いためnulloptになる。
    Board full(2, 2, 0);
    // 2x2の全セルを、基準位置(0,0)からの相対座標で直接指定して固定する。
    full.lock(Tetromino{PieceType::O, {Offset{0, 0}, Offset{1, 0}, Offset{0, 1}, Offset{1, 1}}}, Position{0, 0});
    assert(!best_placement_reachable(full, PieceType::O, 0, 0, weights).has_value());
    assert(!best_placement_reachable(full, PieceType::I, 0, 0, weights).has_value());

    return 0;
}
