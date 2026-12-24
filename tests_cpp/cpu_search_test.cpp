#include "kadoka/tetris/cpu_search.hpp"

#include "kadoka/tetris/active_piece.hpp"
#include "kadoka/tetris/board_scoring.hpp"

#include <algorithm>
#include <cassert>
#include <vector>

using namespace kadoka::tetris;

// {
//   責務: [lowest_row: 配置候補の最下段の行番号を求める]
//   処理: [ActivePieceの相対座標に候補の基準位置を加え、y座標の最大値を返す]
//   引数: [kind: ミノの種類 candidate: 配置候補]
//   戻り値: [候補のセルのうち最も下の行番号]
// }
int lowest_row(PieceType kind, const PlacementCandidate& candidate) {
    const ActivePiece piece{kind, candidate.x, candidate.y, candidate.rotation};
    int lowest = 0;
    for (const Offset& offset : piece.cells()) {
        lowest = std::max(lowest, candidate.y + offset.y);
    }
    return lowest;
}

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
//   責務: [main: best_placementの選択結果を、底への配置・元盤面の不変・候補なしの各観点で検証する]
//   処理: [1: 空盤面のOミノが底に置かれた候補から選ばれ、評価点が全候補以上であることを確認する 2: 占有セルのある盤面で元の盤面が変わらないことを確認する 3: 置けない盤面でnulloptになることを確認する 4: 先頭行だけ塞がれ下に空きがある盤面でも候補が無くnulloptになることを確認する]
//   引数: [なし]
//   戻り値: [全assertが成立すれば0]
// }
int main() {
    const BoardWeights weights{};

    // 空盤面（幅10・表示20・隠し行2）。底の行は総行数22の21行目。
    const Board empty(10, 20, 2);
    const int bottom_row = empty.height() - 1;

    // 空盤面のOミノ: 底に置いた配置が最も高い評価点を持つはず。
    const std::optional<ScoredPlacement> chosen = best_placement(empty, PieceType::O, weights);
    assert(chosen.has_value());
    assert(lowest_row(PieceType::O, chosen->placement) == bottom_row);

    // 選ばれた評価点は、全候補の評価点以上であること。
    // 同じ評価点の候補が複数ある場合は、列挙順で先頭の候補が選ばれること。
    const std::vector<PlacementCandidate> candidates = enumerate_hard_drop_placements(empty, PieceType::O);
    assert(!candidates.empty());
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
    assert(chosen->score == score_after_clear(empty, PieceType::O, chosen->placement, weights));

    // 占有セルのある盤面: 穴1つの行を下端へ追加し、best_placementが元の盤面を変えないこと。
    Board board(10, 20, 2);
    static_cast<void>(board.add_garbage({4}));
    const std::vector<Position> before = board.occupied_cells();
    const int width_before = board.width();
    const int height_before = board.height();

    const std::optional<ScoredPlacement> with_garbage = best_placement(board, PieceType::T, weights);
    assert(with_garbage.has_value());
    assert(board.occupied_cells() == before);
    assert(board.width() == width_before);
    assert(board.height() == height_before);

    // 置けない盤面: 2x2の盤面を全面埋めると、どのミノも先頭行に置けず候補が無い。
    Board full(2, 2, 0);
    // 2x2の全セルを、基準位置(0,0)からの相対座標で直接指定して固定する。
    full.lock(Tetromino{PieceType::O, {Offset{0, 0}, Offset{1, 0}, Offset{0, 1}, Offset{1, 1}}}, Position{0, 0});
    assert(enumerate_hard_drop_placements(full, PieceType::O).empty());
    assert(!best_placement(full, PieceType::O, weights).has_value());
    assert(!best_placement(full, PieceType::I, weights).has_value());

    // 天井だけ塞がれた盤面: 幅4・高さ3の先頭行を全面埋めると、下の2行が空いていても、
    // O・Tのミノはy=0で置けず候補が無い。空盤面では同じミノに候補があることも確認する。
    // Iは回転0の相対座標がy=1から始まるため、この盤面でも候補が残る（テストの対象外）。
    const Board open(4, 3, 0);
    Board capped(4, 3, 0);
    capped.lock(Tetromino{PieceType::I, {Offset{0, 0}, Offset{1, 0}, Offset{2, 0}, Offset{3, 0}}}, Position{0, 0});
    for (const PieceType kind : {PieceType::O, PieceType::T}) {
        assert(!enumerate_hard_drop_placements(open, kind).empty());
        assert(enumerate_hard_drop_placements(capped, kind).empty());
        assert(!best_placement(capped, kind, weights).has_value());
    }

    return 0;
}
