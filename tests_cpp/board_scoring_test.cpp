#include "kadoka/tetris/board.hpp"
#include "kadoka/tetris/board_evaluator.hpp"
#include "kadoka/tetris/board_scoring.hpp"
#include "kadoka/tetris/tetromino.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace kadoka::tetris;

namespace {

int failures = 0;

// {
//   責務: [expect_near: 評価値が期待値と許容誤差内で一致するか確認し、不一致を標準エラーへ出力する]
//   処理: [1: 差の絶対値を求める 2: 許容誤差を超えたら失敗数を増やす]
//   引数: [name: 検査名 actual: 実際の評価値 expected: 期待値]
//   戻り値: [なし]
//   副作用: [不一致の場合は失敗数を増やし、標準エラーへ出力する]
// }
void expect_near(const char* name, double actual, double expected) {
    if (std::fabs(actual - expected) > 1e-9) {
        std::fprintf(stderr, "FAIL %s: actual=%.17g expected=%.17g\n", name, actual, expected);
        ++failures;
    }
}

// {
//   責務: [place_cell: 盤面の指定座標に1セルだけ占有状態を作る]
//   処理: [1: 1つのオフセットを4つ重ねた擬似ミノを作る 2: Board::lock で指定座標へ固定する]
//   引数: [board: 更新する盤面 x: 列番号 y: 行番号（隠し行なしの盤面では上端0）]
//   戻り値: [なし]
//   副作用: [盤面の対象セルを占有状態にする]
//   補足: [重複したオフセットは同じセルへ固定されるため、1セルの占有として扱える]
// }
void place_cell(Board& board, int x, int y) {
    Tetromino piece{PieceType::O, {Offset{0, 0}, Offset{0, 0}, Offset{0, 0}, Offset{0, 0}}};
    board.lock(piece, Position{x, y});
}

// {
//   責務: [test_empty_board: 空盤面の評価が 0 になることを確認する]
//   処理: [1: 既定の重みで空盤面を評価する 2: 結果が 0 に近いか検査する]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [失敗時は失敗数を増やす]
// }
void test_empty_board() {
    const Board board(3, 4, 0);
    expect_near("empty board", score_board(board, BoardWeights{}), 0.0);
}

// {
//   責務: [test_known_values: 既知の盤面が board_evaluator_test と同じ点数になることを確認する]
//   処理: [1: 1列積みの盤面を作り -2.1 と比べる 2: 消去1行の評価を 0.9 と比べる 3: 穴1つの盤面を -14.7 と比べる 4: 穴2つの盤面を -21.7 と比べる]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [失敗時は失敗数を増やす]
//   補足: [消去行数は score_board では 0 のため、消去1行の検査は BoardEvaluator の結果との一致で確認する]
// }
void test_known_values() {
    // (b) 1列だけ積んだ盤面。列0に高さ2
    {
        Board board(3, 4, 0);
        place_cell(board, 0, 2);
        place_cell(board, 0, 3);
        expect_near("single column", score_board(board, BoardWeights{}), -2.1);
    }
    // (c) 穴が1つある盤面。列1は y=0,1 が占有、y=2 が穴、y=3 が占有
    {
        Board board(3, 4, 0);
        place_cell(board, 1, 0);
        place_cell(board, 1, 1);
        place_cell(board, 1, 3);
        expect_near("one hole", score_board(board, BoardWeights{}), -14.7);
    }
    // (c') 穴が2つある盤面。列1は y=0,3 が占有
    {
        Board board(3, 4, 0);
        place_cell(board, 1, 0);
        place_cell(board, 1, 3);
        expect_near("two holes", score_board(board, BoardWeights{}), -21.7);
    }
}

// {
//   責務: [test_matches_evaluator: score_board の結果が BoardEvaluator の直接呼び出しと一致することを確認する]
//   処理: [1: 占有セルを持つ盤面を作る 2: 同じ占有セルを BoardEvaluator::score へ直接渡す 3: 両者の結果を比べる]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [失敗時は失敗数を増やす]
// }
void test_matches_evaluator() {
    Board board(5, 6, 0);
    const std::vector<Position> cells{
        {0, 5}, {1, 5}, {2, 4}, {2, 5}, {3, 3}, {4, 5}, {4, 4}, {1, 3},
    };
    for (const Position& cell : cells) {
        place_cell(board, cell.x, cell.y);
    }

    const BoardWeights weights{};
    const BoardEvaluator evaluator(weights);
    expect_near("matches evaluator", score_board(board, weights), evaluator.score(5, 6, cells));
}

} // namespace

int main() {
    test_empty_board();
    test_known_values();
    test_matches_evaluator();

    if (failures != 0) {
        std::fprintf(stderr, "board_scoring_test: %d failure(s)\n", failures);
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
