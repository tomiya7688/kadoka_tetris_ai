#include "kadoka/tetris/placement_search.hpp"

#include "kadoka/tetris/active_piece.hpp"

#include <algorithm>
#include <array>
#include <cstddef>

namespace kadoka::tetris {

namespace {

// {
//   責務: [absolute_cells: 配置候補の4セルを盤面座標に変換し、比較しやすい順に並べる]
//   処理: [1: 相対座標に基準位置を加える 2: y・xの順に整列する]
//   引数: [offsets: ミノの相対座標 x: 基準列 y: 基準行]
//   戻り値: [盤面座標の4セル。y・xの昇順に並ぶ]
//   補足: [同じ最終位置の判定に使うため、順序は常に一定にする]
// }
std::array<Position, 4> absolute_cells(const std::array<Offset, 4>& offsets, int x, int y) {
    std::array<Position, 4> cells{};
    for (std::size_t i = 0; i < cells.size(); ++i) {
        cells[i] = Position{x + offsets[i].x, y + offsets[i].y};
    }
    std::sort(cells.begin(), cells.end(), [](const Position& lhs, const Position& rhs) {
        if (lhs.y != rhs.y) {
            return lhs.y < rhs.y;
        }
        return lhs.x < rhs.x;
    });
    return cells;
}

}  // namespace

/*
{
  "責務": { "enumerate_hard_drop_placements": "指定ミノを回転0から3・全列でハードドロップした際に到達する配置候補を列挙する純関数" },
  "処理": [
    "回転ごとに、x=0からwidth-1までの各列で y=0 に置けるかを調べる",
    "置ける列では、1行ずつ下へ落として置けなくなる直前の最下位yを求める",
    "最終セル集合が既に登録済みの候補は捨てる",
    "(rotation, x)の順に並べて返す"
  ],
  "引数": {
    "board": "配置先の盤面。変更しない",
    "kind": "操作中ミノの種類"
  },
  "戻り値": { "candidates": "ハードドロップで到達する配置候補の一覧" },
  "副作用": "なし",
  "エラー": { "std::invalid_argument": "kindが未知の値ならActivePiece::cellsから伝播する" },
  "補足": [
    "横移動の途中の経路（壁や天井を通る経路）は見ない",
    "y=0で置けない列は落下できないため候補に入らない",
    "回転0から3の順、列の左から右の順に走査するため、重複時は先に見つかった候補が残る"
  ]
}
*/
std::vector<PlacementCandidate> enumerate_hard_drop_placements(const Board& board, PieceType kind) {
    std::vector<PlacementCandidate> candidates;
    // 登録済みの最終セル集合。重複判定に使う。
    std::vector<std::array<Position, 4>> seen_cells;

    for (int rotation = 0; rotation < 4; ++rotation) {
        // 回転後の相対座標。ActivePiece::cellsは最小x・最小yを0へ移した形を返す。
        ActivePiece probe{kind, 0, 0, rotation};
        const std::array<Offset, 4> offsets = probe.cells();
        const Tetromino piece{kind, offsets};

        for (int x = 0; x < board.width(); ++x) {
            // 上端（y=0）で置けない列は、天井を通らずに到達できないため除外する。
            if (!board.can_place(piece, Position{x, 0})) {
                continue;
            }

            // 1行ずつ下へ落とし、置けなくなる直前の行を最下位とする。
            int y = 0;
            while (board.can_place(piece, Position{x, y + 1})) {
                ++y;
            }

            // 同じ最終位置は1つだけ残す。先に見つかった候補を優先する。
            const std::array<Position, 4> cells = absolute_cells(offsets, x, y);
            const bool duplicated = std::any_of(seen_cells.begin(), seen_cells.end(),
                                                [&cells](const std::array<Position, 4>& other) {
                                                    return other == cells;
                                                });
            if (duplicated) {
                continue;
            }

            seen_cells.push_back(cells);
            candidates.push_back(PlacementCandidate{rotation, x, y});
        }
    }

    return candidates;
}

}  // namespace kadoka::tetris
