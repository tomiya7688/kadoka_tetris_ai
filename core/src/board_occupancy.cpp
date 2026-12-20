#include "kadoka/tetris/board_occupancy.hpp"

namespace kadoka::tetris {

// {
//   責務: [occupied_cells_for_evaluator: Board の占有セルを BoardEvaluator の入力形式へ変換する]
//   処理: [1: 列数と可視行数を入力へ写す 2: Board の全占有セルを走査し隠し行のセルを除外する 3: 可視行のセルのy座標から隠し行数を引く]
//   引数: [board: 変換元の盤面]
//   戻り値: [評価器へ渡す入力。占有セルは可視行の上端を0とする座標]
//   副作用: [なし]
//   エラー: [なし]
//   補足: [Board::occupied_cells は隠し行を含む上端0の座標を返すため、隠し行数だけ下へずらして可視行の基準に合わせる]
// }
BoardEvaluatorInput occupied_cells_for_evaluator(const Board& board) {
    BoardEvaluatorInput input;
    input.width = board.width();
    input.height = board.visible_height();

    // 隠し行の上端からの行数。この行より上にあるセルは評価対象に含めない
    const int hidden_rows = board.hidden_rows();
    for (const Position& cell : board.occupied_cells()) {
        // 隠し行の占有セルは可視領域の外なので無視する
        if (cell.y < hidden_rows) {
            continue;
        }
        // 可視行の上端を0とする座標へ変換する
        input.occupied.push_back(Position{cell.x, cell.y - hidden_rows});
    }
    return input;
}

}  // namespace kadoka::tetris
