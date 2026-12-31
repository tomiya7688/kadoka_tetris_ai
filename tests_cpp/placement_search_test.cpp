#include "kadoka/tetris/placement_search.hpp"

#include "kadoka/tetris/active_piece.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>

#include <vector>

using namespace kadoka::tetris;

// {
//   責務: [cells_of: 候補を盤面上の占有セル集合へ変換する]
//   処理: [ActivePieceの相対座標に候補の基準位置を加え、y・xの順に並べる]
//   引数: [kind: ミノの種類 candidate: 配置候補]
//   戻り値: [盤面上の4セル。y・xの昇順]
// }
std::vector<Position> cells_of(PieceType kind, const PlacementCandidate& candidate) {
    const ActivePiece piece{kind, candidate.x, candidate.y, candidate.rotation};
    std::vector<Position> cells;
    for (const Offset& offset : piece.cells()) {
        cells.push_back(Position{candidate.x + offset.x, candidate.y + offset.y});
    }
    std::sort(cells.begin(), cells.end(),
              [](const Position& lhs, const Position& rhs) { return lhs.y != rhs.y ? lhs.y < rhs.y : lhs.x < rhs.x; });
    return cells;
}

// {
//   責務: [main: 配置候補の列挙を、底への配置・候補数・盤面不変の観点で検証する]
//   処理: [1: 空盤面のOミノが全候補で底に置かれることを確認する 2: Iミノの候補数を列数から確認する 3: 占有の有る盤面で落下が止まることと盤面不変を確認する]
//   引数: [なし]
//   戻り値: [全assertが成立すれば0]
// }
int main() {
    // 空盤面（幅10・表示20・隠し行2）。総行数は22で、底の行は21。
    const Board empty(10, 20, 2);
    const int bottom_row = empty.height() - 1;

    // Oミノ: 4回転すべて同じ形なので、列の数だけ候補が残る。
    const std::vector<PlacementCandidate> o_candidates = enumerate_hard_drop_placements(empty, PieceType::O);
    assert(o_candidates.size() == 9);
    for (const PlacementCandidate& candidate : o_candidates) {
        // 各候補の最下段が盤面の底に一致すること。
        const std::vector<Position> cells = cells_of(PieceType::O, candidate);
        int lowest = 0;
        for (const Position& cell : cells) {
            lowest = std::max(lowest, cell.y);
        }
        assert(lowest == bottom_row);
        // 候補の位置には実際に置けること。
        const Tetromino piece{PieceType::O, ActivePiece{PieceType::O, 0, 0, candidate.rotation}.cells()};
        assert(empty.can_place(piece, Position{candidate.x, candidate.y}));
    }

    // Iミノ: 回転0・2は水平（幅4、列0から6の7通り）、回転1・3は垂直（列0から9の10通り）。
    // 水平と垂直で同じ最終位置は存在しないため、重複を除いた合計は17。
    const std::vector<PlacementCandidate> i_candidates = enumerate_hard_drop_placements(empty, PieceType::I);
    const int horizontal_columns = empty.width() - 3;
    const int vertical_columns = empty.width();
    assert(i_candidates.size() == static_cast<std::size_t>(horizontal_columns + vertical_columns));

    // 候補の順序は (rotation, x) の昇順であること。
    for (std::size_t i = 1; i < i_candidates.size(); ++i) {
        const PlacementCandidate& prev = i_candidates[i - 1];
        const PlacementCandidate& next = i_candidates[i];
        assert(prev.rotation < next.rotation || (prev.rotation == next.rotation && prev.x < next.x));
    }

    // 最終セル集合の重複がないこと。
    std::vector<std::vector<Position>> unique_cells;
    for (const PlacementCandidate& candidate : i_candidates) {
        const std::vector<Position> cells = cells_of(PieceType::I, candidate);
        assert(std::find(unique_cells.begin(), unique_cells.end(), cells) == unique_cells.end());
        unique_cells.push_back(cells);
    }
    assert(unique_cells.size() == i_candidates.size());

    // 盤面が変わらないこと。Oミノを底に置いた盤面で列挙し、占有セルを比較する。
    Board board(10, 20, 2);
    board.lock(make_tetromino(PieceType::O), Position{0, 20});
    const std::vector<Position> before = board.occupied_cells();
    const std::vector<PlacementCandidate> blocked_candidates = enumerate_hard_drop_placements(board, PieceType::T);
    const std::vector<Position> after = board.occupied_cells();
    assert(before == after);
    assert(!blocked_candidates.empty());

    // 落下の停止: 列0・1の底が埋まっているため、回転0のOミノは列0で y=18 に止まる。
    const std::vector<PlacementCandidate> blocked_o = enumerate_hard_drop_placements(board, PieceType::O);
    const auto found = std::find(blocked_o.begin(), blocked_o.end(), PlacementCandidate{0, 0, 18});
    assert(found != blocked_o.end());
    assert(std::find(blocked_o.begin(), blocked_o.end(), PlacementCandidate{0, 0, 20}) == blocked_o.end());

    return 0;
}
