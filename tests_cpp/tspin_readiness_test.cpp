#include "kadoka/tetris/tspin_readiness.hpp"

#include "kadoka/tetris/tetromino.hpp"

#include <cstdio>
#include <vector>

using namespace kadoka::tetris;
using namespace kadoka::tetris::tspin_readiness;

namespace {

// {
//   責務: [expect_attack: 盤面1件の best_attack の結果を期待値と比べ、結果を表示する]
//   処理: [1: best_attack を呼ぶ 2: 期待値と一致するか比べる 3: 結果を1行表示する]
//   引数: [name: ケース名 cells: 可視セル座標 width: 盤面の幅 height: 盤面の高さ expected: 期待する攻撃量]
//   戻り値: [一致すれば true]
//   副作用: [標準出力へ結果を1行書く]
//   補足: [assert を使わず、NDEBUG の有無に関係なく判定する]
// }
bool expect_attack(const char* name, const std::vector<Position>& cells, int width, int height, int expected) {
    const int actual = best_attack(cells, width, height);
    const bool ok = actual == expected;
    std::printf("%s %s: expected=%d actual=%d\n", ok ? "PASS" : "FAIL", name, expected, actual);
    return ok;
}

} // namespace

// {
//   責務: [main: T-Spin 準備度の旧版（Python）と同じ期待値を検証する]
//   処理: [1: 空盤面と旧版の例を確認する 2: 旧版の分岐（単発・二重・三重・パーフェクトクリア）を確認する 3: 寸法不正と範囲外セルの扱いを確認する]
//   引数: [なし]
//   戻り値: [全ケースが一致すれば0、1件でも不一致なら1]
//   副作用: [標準出力へ各ケースの結果を書く]
//   補足: [期待値は旧版 visible_t_spin_readiness.py の best_attack を同じ盤面で実行した結果]
// }
int main() {
    bool all_ok = true;

    // 空盤面と、旧版テスト test_readiness_detects_visible_t_spin_single_slot の盤面を確認する。
    all_ok &= expect_attack("empty_4x4", {}, 4, 4, 0);
    all_ok &= expect_attack("legacy_single_slot_4x4", {{0, 0}, {2, 0}, {0, 2}, {3, 1}}, 4, 4, 2);

    // 候補行はあるが、T を置いても消去にならない（落下可能な、または3隅に満たない）盤面は0になる。
    all_ok &= expect_attack("no_t_spin_clear_4x3", {{0, 0}, {2, 0}, {1, 1}, {2, 1}, {0, 2}, {2, 2}}, 4, 3, 0);

    // 旧版の分岐: T-Spin の基本攻撃表（単発・二重・三重）と、パーフェクトクリアの加算。
    all_ok &= expect_attack("t_spin_single_base_2_4x5",
                            {{0, 0}, {0, 1}, {1, 1}, {0, 3}, {2, 3}, {3, 3}, {0, 4}, {1, 4}, {2, 4}}, 4, 5, 2);
    all_ok &= expect_attack("t_spin_double_base_4_3x3", {{0, 0}, {2, 0}, {2, 2}}, 3, 3, 4);
    all_ok &=
        expect_attack("t_spin_triple_base_6_3x4", {{0, 0}, {2, 0}, {0, 1}, {0, 2}, {2, 2}, {0, 3}, {2, 3}}, 3, 4, 6);
    all_ok &= expect_attack("t_spin_double_perfect_clear_14_3x3", {{0, 1}, {2, 1}}, 3, 3, 14);
    all_ok &= expect_attack("t_spin_triple_perfect_clear_16_3x3", {{0, 0}, {2, 0}, {0, 1}, {0, 2}, {2, 2}}, 3, 3, 16);

    // 旧版の寸法不正（幅0・高さ0・負の幅）と範囲外セルは、例外にせず0を返す。
    all_ok &= expect_attack("width_zero", {{0, 0}}, 0, 4, 0);
    all_ok &= expect_attack("height_zero", {{0, 0}}, 4, 0, 0);
    all_ok &= expect_attack("width_negative", {}, -1, 4, 0);
    all_ok &= expect_attack("out_of_range_cells_4x4", {{9, 0}, {-1, 3}}, 4, 4, 0);

    // 高さ1の盤面は T の縦幅（2行）に満たないため、消去候補行があっても配置できず0になる。
    all_ok &= expect_attack("height_below_t_size_3x1", {{0, 0}, {1, 0}}, 3, 1, 0);

    std::printf("%s\n", all_ok ? "ALL PASS" : "SOME FAILED");
    return all_ok ? 0 : 1;
}
