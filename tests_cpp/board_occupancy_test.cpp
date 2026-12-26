#include "kadoka/tetris/board.hpp"
#include "kadoka/tetris/board_occupancy.hpp"
#include "kadoka/tetris/tetromino.hpp"

#include <cstddef>
#include <cstdio>

using namespace kadoka::tetris;

namespace {

int failures = 0;

// {
//   責務: [expect_true: 条件が成り立つか確認し、不成立を標準エラーへ出力する]
//   処理: [1: 条件を調べる 2: 偽なら失敗数を増やして出力する]
//   引数: [name: 検査名 condition: 確認する条件]
//   戻り値: [なし]
//   副作用: [条件が偽の場合は失敗数を増やし、標準エラーへ出力する]
// }
void expect_true(const char* name, bool condition) {
    if (!condition) {
        std::fprintf(stderr, "FAIL %s\n", name);
        ++failures;
    }
}

// {
//   責務: [place_cell: 盤面の指定座標に1セルだけ占有状態を作る]
//   処理: [1: 1つのオフセットを4つ重ねた擬似ミノを作る 2: Board::lock で指定座標へ固定する]
//   引数: [board: 更新する盤面 x: 列番号 y: 隠し行を含む行番号]
//   戻り値: [なし]
//   副作用: [盤面の対象セルを占有状態にする]
//   補足: [重複したオフセットは同じセルへ固定されるため、1セルの占有として扱える]
// }
void place_cell(Board& board, int x, int y) {
    Tetromino piece{PieceType::O, {Offset{0, 0}, Offset{0, 0}, Offset{0, 0}, Offset{0, 0}}};
    board.lock(piece, Position{x, y});
}

// {
//   責務: [test_empty_board: 空盤面の変換結果が寸法だけを持つ空の入力になることを確認する]
//   処理: [1: 空盤面を変換する 2: 幅・高さ・占有セル数を検査する]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [失敗時は失敗数を増やす]
// }
void test_empty_board() {
    const Board board(10, 20, 2);
    const BoardEvaluatorInput input = occupied_cells_for_evaluator(board);
    expect_true("empty board width", input.width == 10);
    expect_true("empty board height is visible rows", input.height == 20);
    expect_true("empty board has no occupied cells", input.occupied.empty());
}

// {
//   責務: [test_single_visible_cell: 可視行の1セルが上端0基準の座標へ変換されることを確認する]
//   処理: [1: 隠し行2・可視行20の盤面の可視領域の中央付近に1セル置く 2: 変換後の座標が隠し行数を引いた値になるか検査する]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [失敗時は失敗数を増やす]
// }
void test_single_visible_cell() {
    Board board(10, 20, 2);
    // 盤面の隠し行を含む座標で、行5（可視行3）の列4に占有セルを置く
    place_cell(board, 4, 5);
    const BoardEvaluatorInput input = occupied_cells_for_evaluator(board);
    expect_true("single cell height", input.height == 20);
    expect_true("single cell count", input.occupied.size() == 1);
    expect_true("single cell converted", input.occupied.size() == 1 && input.occupied[0] == Position{4, 3});
}

// {
//   責務: [test_visible_top_row_cell: 可視行の最上段の占有が y=0 として変換されることを確認する]
//   処理: [1: 隠し行2の直下（盤面の行2）の列0に占有を置く 2: 変換結果が y=0 の1セルになるか検査する]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [失敗時は失敗数を増やす]
//   補足: [隠し行の占有は除外されるため、隠し行に同じ列のセルを置いても結果は1セルのままになることも確認する]
// }
void test_visible_top_row_cell() {
    Board board(10, 20, 2);
    // 可視領域の最上段（隠し行の直下）の列0を占有する
    place_cell(board, 0, 2);
    // 隠し行の占有は評価対象外として除外されることを確認するため、隠し行にも1セル置く
    place_cell(board, 9, 0);
    const BoardEvaluatorInput input = occupied_cells_for_evaluator(board);
    expect_true("top row count excludes hidden", input.occupied.size() == 1);
    expect_true("top row converted to y=0",
                input.occupied.size() == 1 && input.occupied[0] == Position{0, 0});
}

// {
//   責務: [test_board_original_unchanged: 変換が盤面を変更しないことを確認する]
//   処理: [1: 変換前後の占有セル数を比べる 2: 変換後も隠し行を含む占有セル数が変わらないか検査する]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [失敗時は失敗数を増やす]
// }
void test_board_unchanged() {
    Board board(10, 20, 2);
    place_cell(board, 1, 0);
    place_cell(board, 2, 3);
    const std::size_t before = board.occupied_cells().size();
    (void)occupied_cells_for_evaluator(board);
    expect_true("board unchanged after conversion", board.occupied_cells().size() == before);
}

}  // namespace

int main() {
    test_empty_board();
    test_single_visible_cell();
    test_visible_top_row_cell();
    test_board_unchanged();
    if (failures != 0) {
        std::fprintf(stderr, "board_occupancy_test: %d failure(s)\n", failures);
        return 1;
    }
    return 0;
}
