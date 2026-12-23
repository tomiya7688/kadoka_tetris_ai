#include "kadoka/tetris/reachable_placement.hpp"

#include "kadoka/tetris/active_piece.hpp"
#include "kadoka/tetris/board.hpp"
#include "kadoka/tetris/placement_search.hpp"
#include "kadoka/tetris/tetromino.hpp"

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <cstdio>
#include <vector>

using namespace kadoka::tetris;

// {
//   責務: [cells_of: 配置候補を盤面上の占有セル集合へ変換し、比較しやすい順に並べる]
//   処理: [1: ActivePieceの相対座標に候補の基準位置を加える 2: y・xの昇順に整列する]
//   引数: [kind: ミノの種類 candidate: 配置候補]
//   戻り値: [盤面上の4セル。y・xの昇順に並ぶ]
//   副作用: [なし]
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
//   責務: [contains_cell_set: 占有セル集合の一覧に指定の集合が含まれるかを調べる]
//   処理: [一覧を先頭から比較し、一致する要素があればtrueを返す]
//   引数: [sets: 占有セル集合の一覧 cells: 探す占有セル集合]
//   戻り値: [含まれればtrue、なければfalse]
//   副作用: [なし]
// }
bool contains_cell_set(const std::vector<std::vector<Position>>& sets, const std::vector<Position>& cells) {
    return std::find(sets.begin(), sets.end(), cells) != sets.end();
}

// {
//   責務: [cell_sets_of: 配置候補の一覧を占有セル集合の一覧へ変換する]
//   処理: [各候補についてcells_ofを呼び出し、順に集める]
//   引数: [kind: ミノの種類 candidates: 配置候補の一覧]
//   戻り値: [候補と同じ順の占有セル集合の一覧]
//   副作用: [なし]
// }
std::vector<std::vector<Position>> cell_sets_of(PieceType kind, const std::vector<PlacementCandidate>& candidates) {
    std::vector<std::vector<Position>> sets;
    for (const PlacementCandidate& candidate : candidates) {
        sets.push_back(cells_of(kind, candidate));
    }
    return sets;
}

// {
//   責務: [is_strictly_ordered: 配置候補の一覧が(x, y, rotation)の昇順で重複なく並ぶかを調べる]
//   処理: [隣り合う2件を比較し、昇順でなければfalseを返す]
//   引数: [candidates: 配置候補の一覧]
//   戻り値: [昇順で重複がなければtrue]
//   副作用: [なし]
// }
bool is_strictly_ordered(const std::vector<PlacementCandidate>& candidates) {
    for (std::size_t i = 1; i < candidates.size(); ++i) {
        const PlacementCandidate& prev = candidates[i - 1];
        const PlacementCandidate& next = candidates[i];
        const bool ordered = prev.x != next.x   ? prev.x < next.x
                             : prev.y != next.y ? prev.y < next.y
                                                : prev.rotation < next.rotation;
        if (!ordered) {
            return false;
        }
    }
    return true;
}

// {
//   責務: [main: 到達配置の列挙を、ハードドロップ集合との包含・盤面不変・出発点不正・順序の観点で検証する]
//   処理: [1: 空盤面の全ミノでハードドロップ集合が到達集合に含まれることを確認する 2: 穴へ潜る配置が増えることを確認する 3: 盤面が変わらないことを確認する 4: 置けない出発点で空になることを確認する 5: 出力の順序と重複がないことを確認する]
//   引数: [なし]
//   戻り値: [全assertが成立すれば0]
//   副作用: [成功時に確認結果を標準出力へ表示する]
// }
int main() {
    // 空盤面（幅10・表示20・隠し行2）。出発点の行から全列へ横移動できる。
    const Board empty(10, 20, 2);
    const Position spawn_position{3, 0};
    const PieceType all_kinds[] = {PieceType::I, PieceType::O, PieceType::T, PieceType::S,
                                   PieceType::Z, PieceType::J, PieceType::L};

    // 空盤面では、どの種類もハードドロップ到達の配置が到達集合の部分集合になる。
    for (const PieceType kind : all_kinds) {
        const std::vector<PlacementCandidate> reachable =
            enumerate_reachable_placements(empty, kind, spawn_position.x, spawn_position.y);
        const std::vector<PlacementCandidate> hard_drop = enumerate_hard_drop_placements(empty, kind);
        assert(!reachable.empty());
        assert(reachable.size() >= hard_drop.size());

        const std::vector<std::vector<Position>> reachable_sets = cell_sets_of(kind, reachable);
        for (const PlacementCandidate& candidate : hard_drop) {
            assert(contains_cell_set(reachable_sets, cells_of(kind, candidate)));
        }
    }

    // Oミノ: 空盤面の到達集合は、ハードドロップ集合（列の数だけの9件）を含む。
    const std::vector<PlacementCandidate> o_reachable =
        enumerate_reachable_placements(empty, PieceType::O, spawn_position.x, spawn_position.y);
    const std::vector<PlacementCandidate> o_hard_drop = enumerate_hard_drop_placements(empty, PieceType::O);
    assert(o_hard_drop.size() == 9);
    assert(contains_cell_set(cell_sets_of(PieceType::O, o_reachable), cells_of(PieceType::O, o_hard_drop.front())));

    // 出力は(x, y, rotation)の昇順で重複がなく、各候補は盤面に置け、これ以上は落ちない。
    assert(is_strictly_ordered(o_reachable));
    for (const PlacementCandidate& candidate : o_reachable) {
        const Tetromino piece{PieceType::O, ActivePiece{PieceType::O, 0, 0, candidate.rotation}.cells()};
        assert(empty.can_place(piece, Position{candidate.x, candidate.y}));
        assert(!empty.can_place(piece, Position{candidate.x, candidate.y + 1}));
    }

    // 同じ入力を2回呼んでも結果が一致する（決定的）。
    assert(enumerate_reachable_placements(empty, PieceType::T, spawn_position.x, spawn_position.y) ==
           enumerate_reachable_placements(empty, PieceType::T, spawn_position.x, spawn_position.y));

    // 穴へ潜る配置: 幅4の盤面で左下の1セルを埋め、Tミノを出発させる。
    // 横移動だけでは到達しない、上から直接落とせない配置が到達集合に増える。
    Board pocket(4, 4, 0);
    const Tetromino dot{PieceType::O, {Offset{0, 0}, Offset{0, 0}, Offset{0, 0}, Offset{0, 0}}};
    pocket.lock(dot, Position{0, 0});
    const std::vector<PlacementCandidate> pocket_reachable = enumerate_reachable_placements(pocket, PieceType::T, 1, 0);
    const std::vector<PlacementCandidate> pocket_hard_drop = enumerate_hard_drop_placements(pocket, PieceType::T);
    assert(pocket_reachable.size() > pocket_hard_drop.size());
    // 増えた配置は、いずれも盤面に置けて、これ以上落ちない位置である。
    for (const PlacementCandidate& candidate : pocket_reachable) {
        const Tetromino piece{PieceType::T, ActivePiece{PieceType::T, 0, 0, candidate.rotation}.cells()};
        assert(pocket.can_place(piece, Position{candidate.x, candidate.y}));
        assert(!pocket.can_place(piece, Position{candidate.x, candidate.y + 1}));
    }
    assert(is_strictly_ordered(pocket_reachable));

    // 盤面は変更しない。
    Board changed(10, 20, 2);
    changed.lock(dot, Position{0, 21});
    const std::vector<Position> before = changed.occupied_cells();
    (void)enumerate_reachable_placements(changed, PieceType::L, spawn_position.x, spawn_position.y);
    assert(changed.occupied_cells() == before);

    // 出発点が置けなければ空を返す（盤面の外、または占有セルと重なる出発点）。
    assert(enumerate_reachable_placements(empty, PieceType::O, -5, 0).empty());
    Board blocked(4, 4, 0);
    blocked.lock(dot, Position{1, 0});
    // Oミノの出発点(0, 0)は(1, 0)の占有セルと重なる。
    assert(enumerate_reachable_placements(blocked, PieceType::O, 0, 0).empty());

    std::printf("reachable placement: all checks passed\n");
    return 0;
}
