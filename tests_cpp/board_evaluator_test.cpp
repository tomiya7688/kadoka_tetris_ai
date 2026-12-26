#include "kadoka/tetris/board_evaluator.hpp"
#include "kadoka/tetris/tetromino.hpp"

#include <cmath>
#include <cstdio>
#include <stdexcept>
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
//   責務: [expect_throws: 関数が std::invalid_argument を送出するか確認する]
//   処理: [1: 評価を実行する 2: invalid_argument が送出されなければ失敗数を増やす]
//   引数: [name: 検査名 evaluate: 評価を行う関数]
//   戻り値: [なし]
//   副作用: [送出されない場合は失敗数を増やし、標準エラーへ出力する]
// }
template <typename Fn> void expect_throws(const char* name, Fn evaluate) {
    try {
        evaluate();
        std::fprintf(stderr, "FAIL %s: expected std::invalid_argument\n", name);
        ++failures;
    } catch (const std::invalid_argument&) {
        // 期待どおり
    }
}

} // namespace

int main() {
    // 既定の重みは旧版の値と一致する
    {
        const BoardEvaluator evaluator;
        const BoardWeights& w = evaluator.weights();
        expect_near("default cleared_lines", w.cleared_lines, 3.0);
        expect_near("default aggregate_height", w.aggregate_height, -0.35);
        expect_near("default max_height", w.max_height, -0.45);
        expect_near("default holes", w.holes, -7.0);
        expect_near("default covered_hole_cells", w.covered_hole_cells, -1.25);
        expect_near("default bumpiness", w.bumpiness, -0.25);
    }

    // (a) 空盤面の点数は 0
    {
        const BoardEvaluator evaluator;
        expect_near("empty board", evaluator.score(3, 4, {}), 0.0);
    }

    // (b) 1列だけ積んだ盤面。列0に高さ2、他の列は0
    //     合計 2 * -0.35 + 最大 2 * -0.45 + 凹凸 |2-0| * -0.25 = -2.1
    {
        const BoardEvaluator evaluator;
        const std::vector<Position> cells{{0, 2}, {0, 3}};
        expect_near("single column", evaluator.score(3, 4, cells), -2.1);
        // 消去 1 行を加えると 3.0 増える
        expect_near("single column cleared 1", evaluator.score(3, 4, cells, 1), 0.9);
    }

    // (b') 列0の高さを 3 に増やすと点数が下がる（他の項は同じ）
    //      合計 3 * -0.35 + 最大 3 * -0.45 + 凹凸 |3-0| * -0.25 = -3.15
    //      高さ2の -2.1 との差は -1.05
    {
        const BoardEvaluator evaluator;
        const std::vector<Position> cells{{0, 1}, {0, 2}, {0, 3}};
        const double taller = evaluator.score(3, 4, cells);
        expect_near("single column height 3", taller, -3.15);
        expect_near("height increase delta", taller - (-2.1), -1.05);
    }

    // (c) 穴のある盤面。列1は y=0,1 が占有、y=2 が穴、y=3 が占有
    //     穴 1 つ（上の占有 2 個）、列高 4、凹凸 8
    //     4*-0.35 + 4*-0.45 + 1*-7 + 2*-1.25 + 8*-0.25 = -14.7
    {
        const BoardEvaluator evaluator;
        const std::vector<Position> cells{{1, 0}, {1, 1}, {1, 3}};
        expect_near("one hole", evaluator.score(3, 4, cells), -14.7);
    }

    // (c') 穴が 2 つある列。y=1,2 が穴で、それぞれの上の占有は 1 個
    //      穴 2 個、被覆 2、列高 4、凹凸 8
    //      4*-0.35 + 4*-0.45 + 2*-7 + 2*-1.25 + 8*-0.25 = -21.7
    {
        const BoardEvaluator evaluator;
        const std::vector<Position> cells{{1, 0}, {1, 3}};
        expect_near("two holes", evaluator.score(3, 4, cells), -21.7);
    }

    // (d) 旧 Python の visible_board_evaluator で得た値との照合
    {
        const BoardEvaluator evaluator;
        // 旧 Python: VisibleBoardEvaluator().score(cells, 5, 6, 2) = -25.2
        const std::vector<Position> cells{
            {0, 5}, {1, 5}, {2, 4}, {2, 5}, {3, 3}, {4, 5}, {4, 4}, {1, 3},
        };
        expect_near("python mixed 5x6 cleared 2", evaluator.score(5, 6, cells, 2), -25.2);
    }
    {
        const BoardEvaluator evaluator;
        // 旧 Python: VisibleBoardEvaluator().score({(1,0),(1,3)}, 3, 4, 0) = -21.7
        const std::vector<Position> cells{{1, 0}, {1, 3}};
        expect_near("python two holes", evaluator.score(3, 4, cells), -21.7);
    }

    // 不正入力は std::invalid_argument を送出する
    {
        const BoardEvaluator evaluator;
        expect_throws("width zero", [&] { (void)evaluator.score(0, 4, {}); });
        expect_throws("height zero", [&] { (void)evaluator.score(3, 0, {}); });
        expect_throws("x out of range", [&] { (void)evaluator.score(3, 4, {{3, 0}}); });
        expect_throws("y negative", [&] { (void)evaluator.score(3, 4, {{0, -1}}); });
        expect_throws("y out of range", [&] { (void)evaluator.score(3, 4, {{0, 4}}); });
        expect_throws("negative cleared lines", [&] { (void)evaluator.score(3, 4, {}, -1); });
    }

    if (failures != 0) {
        std::fprintf(stderr, "board_evaluator_test: %d failure(s)\n", failures);
        return 1;
    }
    return 0;
}
