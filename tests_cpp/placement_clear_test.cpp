#include "kadoka/tetris/active_piece.hpp"
#include "kadoka/tetris/board.hpp"
#include "kadoka/tetris/placement_clear.hpp"

#include <cassert>
#include <cstddef>
#include <stdexcept>
#include <vector>

using namespace kadoka::tetris;

namespace {

// {
//   責務: [count_occupied: 盤面の占有セル数を数える]
//   処理: [occupied_cells の結果の件数を返す]
//   引数: [board: 数える盤面]
//   戻り値: [占有セル数]
// }
std::size_t count_occupied(const Board& board) {
    return board.occupied_cells().size();
}

}  // namespace

int main() {
    // 空盤面の底にOミノを置いても消える行はない。
    {
        Board board;
        const ActivePiece piece{PieceType::O, 4, 20, 0};
        const std::size_t before = count_occupied(board);
        assert(lines_cleared_if_placed(board, piece) == 0);
        assert(count_occupied(board) == before);
    }

    // 底の2行に列4だけ穴を空け、縦のIミノで列4を埋めると2行が同時に消える。
    // 元の盤面は変化しないこと。
    {
        Board board;
        const bool overflow = board.add_garbage({4, 4});
        assert(!overflow);
        const std::size_t before = count_occupied(board);
        assert(before == 18);
        assert(!board.occupied(4, 20));
        assert(!board.occupied(4, 21));

        const ActivePiece piece{PieceType::I, 4, 18, 1};
        assert(lines_cleared_if_placed(board, piece) == 2);
        assert(count_occupied(board) == before);
        assert(!board.occupied(4, 20));
        assert(!board.occupied(4, 21));
    }

    // 置けない位置（既存セルとの衝突）は std::invalid_argument。
    {
        Board board;
        const bool overflow = board.add_garbage({4});
        assert(!overflow);
        const ActivePiece piece{PieceType::O, 4, 20, 0};
        bool thrown = false;
        try {
            (void)lines_cleared_if_placed(board, piece);
        } catch (const std::invalid_argument&) {
            thrown = true;
        }
        assert(thrown);
        assert(count_occupied(board) == 9);
    }

    // 盤面外（右端からはみ出す）位置も std::invalid_argument。
    {
        Board board;
        const ActivePiece piece{PieceType::O, 9, 20, 0};
        bool thrown = false;
        try {
            (void)lines_cleared_if_placed(board, piece);
        } catch (const std::invalid_argument&) {
            thrown = true;
        }
        assert(thrown);
    }

    return 0;
}
