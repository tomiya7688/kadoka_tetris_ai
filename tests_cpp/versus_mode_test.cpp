#include "kadoka/tetris/versus_mode.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace kadoka::tetris;

namespace {

int failures = 0;

// {
//   責務: [expect_near: 実数値が期待値と許容誤差内で一致するか確認し、不一致を標準エラーへ出力する]
//   処理: [1: 差の絶対値を求める 2: 許容誤差を超えたら失敗数を増やす]
//   引数: [name: 検査名 actual: 実際の値 expected: 期待値]
//   戻り値: [なし]
//   副作用: [不一致の場合は失敗数を増やし、標準エラーへ出力する]
// }
void expect_near(const char* name, double actual, double expected) {
    if (std::fabs(actual - expected) > 1e-12) {
        std::fprintf(stderr, "FAIL %s: actual=%.17g expected=%.17g\n", name, actual, expected);
        ++failures;
    }
}

// {
//   責務: [expect_mode: 攻守モードが期待値と一致するか確認する]
//   処理: [1: 実際のモードと期待値を比較する 2: 不一致なら失敗数を増やす]
//   引数: [name: 検査名 actual: 実際のモード expected: 期待するモード]
//   戻り値: [なし]
//   副作用: [不一致の場合は失敗数を増やし、標準エラーへ出力する]
// }
void expect_mode(const char* name, VersusMode actual, VersusMode expected) {
    if (actual != expected) {
        std::fprintf(stderr, "FAIL %s: mode=%d expected=%d\n", name, static_cast<int>(actual),
                     static_cast<int>(expected));
        ++failures;
    }
}

// {
//   責務: [make_input: 判定入力を指定値で作る]
//   処理: [1: 各フィールドへ引数を設定する]
//   引数: [own_h: 自分の最大列高 incoming: 自分への妨害 opp_h: 相手の最大列高 opp_incoming: 相手への妨害]
//   戻り値: [作成した判定入力]
//   副作用: [なし]
// }
VersusModeInput make_input(int own_h, int incoming, int opp_h, int opp_incoming) {
    VersusModeInput in;
    in.own_height = own_h;
    in.incoming_garbage = incoming;
    in.opponent_height = opp_h;
    in.opponent_incoming_garbage = opp_incoming;
    return in;
}

// {
//   責務: [test_mode_boundaries: 攻守判定の境界値を確認する]
//   処理: [1: 妨害と列高の境界を個別に判定する 2: Defense 優先の同時成立を判定する]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [不一致の場合は失敗数を増やす]
// }
void test_mode_boundaries() {
    // 自分への妨害 2 は防御条件に届かない。
    expect_mode("incoming=2 neutral", select_versus_mode(make_input(0, 2, 0, 0)), VersusMode::Neutral);
    // 自分への妨害 3 で防御になる。
    expect_mode("incoming=3 defense", select_versus_mode(make_input(0, 3, 0, 0)), VersusMode::Defense);
    // 自分の列高 14 は防御条件に届かない。
    expect_mode("own=14 neutral", select_versus_mode(make_input(14, 0, 0, 0)), VersusMode::Neutral);
    // 自分の列高 15 で防御になる。
    expect_mode("own=15 defense", select_versus_mode(make_input(15, 0, 0, 0)), VersusMode::Defense);
    // 相手の列高 13 は圧力条件に届かない。
    expect_mode("opp_height=13 neutral", select_versus_mode(make_input(0, 0, 13, 0)), VersusMode::Neutral);
    // 相手の列高 14 で圧力になる。
    expect_mode("opp_height=14 pressure", select_versus_mode(make_input(0, 0, 14, 0)), VersusMode::Pressure);
    // 相手への妨害 3 は圧力条件に届かない。
    expect_mode("opp_incoming=3 neutral", select_versus_mode(make_input(0, 0, 0, 3)), VersusMode::Neutral);
    // 相手への妨害 4 で圧力になる。
    expect_mode("opp_incoming=4 pressure", select_versus_mode(make_input(0, 0, 0, 4)), VersusMode::Pressure);
    // 防御と圧力が同時に成立する場合は防御を優先する。
    expect_mode("defense and pressure -> defense",
                select_versus_mode(make_input(15, 3, 14, 4)), VersusMode::Defense);
    // 防御の列高条件だけが成立する場合も防御になる。
    expect_mode("own=15 with pressure -> defense",
                select_versus_mode(make_input(15, 0, 14, 0)), VersusMode::Defense);
    // 防御の妨害条件だけが成立する場合も防御になる。
    expect_mode("incoming=3 with pressure -> defense",
                select_versus_mode(make_input(0, 3, 0, 4)), VersusMode::Defense);
}

// {
//   責務: [test_mode_weights: 各モードの攻撃と準備の重みを確認する]
//   処理: [1: Defense の値を確認する 2: Neutral の値を確認する 3: Pressure の値を確認する]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [不一致の場合は失敗数を増やす]
// }
void test_mode_weights() {
    // Defense の重みを確認する。
    const ModeWeights defense = mode_weights(VersusMode::Defense);
    expect_near("defense attack", defense.attack_weight, 1.0);
    expect_near("defense tspin", defense.tspin_readiness_weight, 0.25);
    expect_near("defense perfect_clear", defense.perfect_clear_readiness_weight, 0.0);

    // Neutral の重みを確認する。
    const ModeWeights neutral = mode_weights(VersusMode::Neutral);
    expect_near("neutral attack", neutral.attack_weight, 2.0);
    expect_near("neutral tspin", neutral.tspin_readiness_weight, 0.75);
    expect_near("neutral perfect_clear", neutral.perfect_clear_readiness_weight, 0.5);

    // Pressure の重みを確認する。
    const ModeWeights pressure = mode_weights(VersusMode::Pressure);
    expect_near("pressure attack", pressure.attack_weight, 4.0);
    expect_near("pressure tspin", pressure.tspin_readiness_weight, 1.25);
    expect_near("pressure perfect_clear", pressure.perfect_clear_readiness_weight, 1.0);
}

// {
//   責務: [test_scale_board_weights: 盤面評価の重みの倍率を確認する]
//   処理: [1: Defense の倍率を確認する 2: Pressure の倍率と据え置きを確認する 3: Neutral の不変を確認する]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [不一致の場合は失敗数を増やす]
// }
void test_scale_board_weights() {
    // 基準となる重みは既定値を使う。
    const BoardWeights base{};

    // Defense の倍率を確認する。
    const BoardWeights defense = scale_board_weights(base, VersusMode::Defense);
    expect_near("defense cleared_lines", defense.cleared_lines, base.cleared_lines * 1.25);
    expect_near("defense aggregate_height", defense.aggregate_height, base.aggregate_height * 1.35);
    expect_near("defense max_height", defense.max_height, base.max_height * 1.50);
    expect_near("defense holes", defense.holes, base.holes * 1.40);
    expect_near("defense covered_hole_cells", defense.covered_hole_cells, base.covered_hole_cells * 1.50);
    expect_near("defense bumpiness", defense.bumpiness, base.bumpiness * 1.10);

    // Pressure の倍率を確認し、穴と被覆セルが変わらないことも確認する。
    const BoardWeights pressure = scale_board_weights(base, VersusMode::Pressure);
    expect_near("pressure cleared_lines", pressure.cleared_lines, base.cleared_lines * 1.75);
    expect_near("pressure aggregate_height", pressure.aggregate_height, base.aggregate_height * 0.85);
    expect_near("pressure max_height", pressure.max_height, base.max_height * 0.85);
    expect_near("pressure holes", pressure.holes, base.holes);
    expect_near("pressure covered_hole_cells", pressure.covered_hole_cells, base.covered_hole_cells);
    expect_near("pressure bumpiness", pressure.bumpiness, base.bumpiness * 0.90);

    // Neutral は基準の重みをそのまま返す。
    const BoardWeights neutral = scale_board_weights(base, VersusMode::Neutral);
    expect_near("neutral cleared_lines", neutral.cleared_lines, base.cleared_lines);
    expect_near("neutral aggregate_height", neutral.aggregate_height, base.aggregate_height);
    expect_near("neutral max_height", neutral.max_height, base.max_height);
    expect_near("neutral holes", neutral.holes, base.holes);
    expect_near("neutral covered_hole_cells", neutral.covered_hole_cells, base.covered_hole_cells);
    expect_near("neutral bumpiness", neutral.bumpiness, base.bumpiness);
}

} // namespace

// {
//   責務: [main: 攻守切替の判定・重み・倍率を検証する]
//   処理: [1: 境界値テストを実行する 2: モード重みと倍率のテストを実行する 3: 失敗数に応じて終了コードを返す]
//   引数: [なし]
//   戻り値: [全て成功なら EXIT_SUCCESS、失敗があれば EXIT_FAILURE]
//   副作用: [失敗の内容を標準エラーへ出力する]
// }
int main() {
    test_mode_boundaries();
    test_mode_weights();
    test_scale_board_weights();

    if (failures != 0) {
        std::fprintf(stderr, "versus_mode tests failed: %d\n", failures);
        return EXIT_FAILURE;
    }
    return EXIT_SUCCESS;
}
