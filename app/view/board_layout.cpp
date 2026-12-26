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

std::vector<CellRect> piece_cell_rects(
    const ActivePiece& piece,
    int hidden_rows,
    int visible_height,
    int cell_size,
    int origin_x,
    int origin_y) {
    // 1セルの大きさは1ピクセル以上でなければ描けない
    if (cell_size < 1) {
        throw std::invalid_argument("cell_size は1以上である必要があります");
    }

    std::vector<CellRect> rects;
    for (const Offset& offset : piece.cells()) {
        // 盤面座標を可視行の座標へ直す（隠し行の分を引く）
        const int visible_y = piece.y + offset.y - hidden_rows;
        // 可視行の外（隠し行）にあるセルは描かない
        if (visible_y < 0 || visible_y >= visible_height) {
            continue;
        }
        rects.push_back(CellRect{
            origin_x + (piece.x + offset.x) * cell_size,
            origin_y + visible_y * cell_size,
            cell_size,
        });
    }
    return rects;
}

std::vector<CellRect> preview_cell_rects(
    PieceType kind,
    int cell_size,
    int origin_x,
    int origin_y) {
    // 1セルの大きさは1ピクセル以上でなければ描けない
    if (cell_size < 1) {
        throw std::invalid_argument("cell_size は1以上である必要があります");
    }

    // 回転0の基本形を、原点（0,0）に置いて座標を求める
    const ActivePiece base{kind, 0, 0, 0};
    std::vector<CellRect> rects;
    rects.reserve(4);
    for (const Offset& offset : base.cells()) {
        rects.push_back(CellRect{
            origin_x + offset.x * cell_size,
            origin_y + offset.y * cell_size,
            cell_size,
        });
    }
    return rects;
}

}  // namespace kadoka::tetris::view
