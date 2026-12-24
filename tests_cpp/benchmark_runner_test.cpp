#include "kadoka/tetris/runtime/benchmark_runner.hpp"

#include <cassert>
#include <cstdint>
#include <stdexcept>

using namespace kadoka::tetris;
using namespace kadoka::tetris::runtime;

// {
//   責務: [main: 1ゲームの実行ループの決定性、配置数の上限、ゲームオーバー時の終了、不正な上限の拒否を assert で確認する]
//   処理: [1: 同じシードの2回実行が一致することを確認する 2: max_pieces=1 で置いた数が1以下になることを確認する 3: ゲームオーバーで早く終わることを確認する 4: max_pieces=5 で置いた数がちょうど上限になることを確認する 5: max_pieces=0 で例外になることを確認する]
//   引数: [なし]
//   戻り値: [全assertが成立すれば0]
// }
namespace {

// {
//   責務: [same_result: 2つの1ゲーム結果がすべての項目で一致するかを返す]
//   処理: [置いた数・消去行数・終了状態・終了時の盤面指標を順に比べる]
//   引数: [a: 比較する結果1, b: 比較する結果2]
//   戻り値: [全項目が一致すれば true]
//   副作用: [なし]
//   エラー: [例外を送出しない]
//   補足: [盤面指標は BoardMetrics の比較演算子を使う]
// }
bool same_result(const BenchmarkGameResult& a, const BenchmarkGameResult& b) {
    return a.placements == b.placements && a.lines == b.lines && a.game_over == b.game_over &&
           a.reached_piece_limit == b.reached_piece_limit && a.final_metrics == b.final_metrics;
}

} // namespace

int main() {
    // 同じシードと強さ・上限なら、2回の実行結果が一致する（決定性）。
    const BenchmarkGameResult first = run_benchmark_game(42, CpuStrength::Easy, 100);
    const BenchmarkGameResult second = run_benchmark_game(42, CpuStrength::Easy, 100);
    assert(same_result(first, second));
    assert(first.placements >= 0);
    assert(first.placements <= 100);

    // 別のシードでも、同じ入力なら同じ結果になる。
    const BenchmarkGameResult other_a = run_benchmark_game(1, CpuStrength::Easy, 100);
    const BenchmarkGameResult other_b = run_benchmark_game(1, CpuStrength::Easy, 100);
    assert(same_result(other_a, other_b));

    // 相手の攻撃を受ける経路（別シードの相手CPU）を含めても、同じ入力なら同じ結果になる。
    const BenchmarkGameResult versus_a = run_benchmark_game(7, CpuStrength::Normal, 300);
    const BenchmarkGameResult versus_b = run_benchmark_game(7, CpuStrength::Normal, 300);
    assert(same_result(versus_a, versus_b));
    assert(versus_a.placements <= 300);

    // 上限1では、置いた数は1以下である。
    const BenchmarkGameResult one = run_benchmark_game(42, CpuStrength::Normal, 1);
    assert(one.placements <= 1);
    assert(one.placements >= 0);
    assert(one.lines >= 0);
    assert(one.reached_piece_limit == (one.placements >= 1));

    // シード2・Easy は少ない配置でゲームオーバーになる。上限より早く終わり、上限には達しない。
    const BenchmarkGameResult over = run_benchmark_game(2, CpuStrength::Easy, 1000);
    assert(over.game_over);
    assert(over.placements < 1000);
    assert(!over.reached_piece_limit);

    // シード1・Easy・上限5では、ゲームオーバーにならず、置いた数がちょうど上限の5になる。
    const BenchmarkGameResult exact = run_benchmark_game(1, CpuStrength::Easy, 5);
    assert(exact.placements == 5);
    assert(!exact.game_over);
    assert(exact.reached_piece_limit);

    // 上限0と負の上限は、例外で拒否する。
    bool zero_rejected = false;
    try {
        (void)run_benchmark_game(42, CpuStrength::Easy, 0);
    } catch (const std::invalid_argument&) {
        zero_rejected = true;
    }
    assert(zero_rejected);

    bool negative_rejected = false;
    try {
        (void)run_benchmark_game(42, CpuStrength::Easy, -1);
    } catch (const std::invalid_argument&) {
        negative_rejected = true;
    }
    assert(negative_rejected);

    return 0;
}
