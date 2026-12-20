#include "kadoka/tetris/placement_clear.hpp"

#include <stdexcept>

namespace kadoka::tetris {

// {
//   責務: [lines_cleared_if_placed: ミノを置いたと仮定したときに消える行数を求める]
//   処理: [1: 4セルと基準位置から配置の可否を確認する 2: 盤面のコピーにミノを固定する 3: コピーで行消去を行い、その戻り値を返す]
//   引数: [board: 現在の盤面 piece: 判定対象の操作中ミノ]
//   戻り値: [消える行数]
//   副作用: [なし。コピーのみを操作する]
//   エラー: [配置できない場合はstd::invalid_argumentを送出する]
// }
int lines_cleared_if_placed(const Board& board, const ActivePiece& piece) {
    const Tetromino tetromino{piece.kind, piece.cells()};
    const Position origin{piece.x, piece.y};

    if (!board.can_place(tetromino, origin)) {
        throw std::invalid_argument("piece cannot be placed on the board");
    }

    // 元の盤面を変えないため、コピーに固定してから消去を判定する。
    Board copy = board;
    copy.lock(tetromino, origin);
    return copy.clear_full_rows();
}

}  // namespace kadoka::tetris
