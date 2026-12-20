#include "board_layout.hpp"

#include "kadoka/tetris/board_occupancy.hpp"

#include <stdexcept>

namespace kadoka::tetris::view {

// {
//   責務: [board_cell_rects の実装。占有セルを可視行の座標へそろえ、画面の矩形へ写す]
//   処理: [1: cell_size を検査する 2: occupied_cells_for_evaluator で可視行の占有セルを得る 3: 各セルを矩形へ写す]
//   引数: [board・cell_size・origin_x・origin_y は宣言側の説明と同じ]
//   戻り値: [占有セルに対応する矩形の一覧]
//   エラー: [cell_size が1未満なら std::invalid_argument]
// }
std::vector<CellRect> board_cell_rects(
    const Board& board,
    int cell_size,
    int origin_x,
    int origin_y) {
    // 1セルの大きさは1ピクセル以上でなければ描けない
    if (cell_size < 1) {
        throw std::invalid_argument("cell_size は1以上である必要があります");
    }

    // 可視行だけの占有セルを取り出す（隠し行は既に除外されている）
    const BoardEvaluatorInput visible = occupied_cells_for_evaluator(board);

    std::vector<CellRect> rects;
    rects.reserve(visible.occupied.size());
    for (const Position& cell : visible.occupied) {
        rects.push_back(CellRect{
            origin_x + cell.x * cell_size,
            origin_y + cell.y * cell_size,
            cell_size,
        });
    }
    return rects;
}

}  // namespace kadoka::tetris::view
