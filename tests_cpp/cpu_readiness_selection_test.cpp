#include "kadoka/tetris/cpu_readiness_selection.hpp"

#include <cassert>
#include <cmath>
#include <stdexcept>

using namespace kadoka::tetris;

namespace {

// {
//   責務: [near: 実数値が期待値と許容誤差内で一致することを assert で確認する]
//   処理: [1: 差の絶対値を求める 2: 許容誤差を超えたら assert で停止させる]
//   引数: [actual: 実際の値 expected: 期待値]
//   戻り値: [なし]
//   副作用: [不一致の場合は assert により異常終了する]
// }
void near(double actual, double expected) {
    assert(std::fabs(actual - expected) <= 1e-12);
}

// {
//   責務: [expect_invalid: 負の入力で std::invalid_argument が送出されることを assert で確認する]
//   処理: [1: readiness_value を呼ぶ 2: invalid_argument を捕捉できなければ assert で停止させる]
//   引数: [mode: 攻守モード attack_base: 基礎火力 tspin: T-Spin 準備度 pc: パーフェクトクリア準備度]
//   戻り値: [なし]
//   副作用: [例外が送出されない場合は assert により異常終了する]
// }
void expect_invalid(VersusMode mode, int attack_base, int tspin, int pc) {
    bool thrown = false;
    try {
        (void)readiness_value(mode, attack_base, tspin, pc);
    } catch (const std::invalid_argument&) {
        thrown = true;
    }
    assert(thrown);
}

// {
//   責務: [test_mode_weights: 3モードそれぞれの重みで手計算の期待値と一致することを確認する]
//   処理: [1: attack=3, tspin=8, pc=10 を使う 2: Defense は 1.0*3 + 0.25*8 + 0.0*10 = 5.0 を確認する 3: Neutral は 2.0*3 + 0.75*8 + 0.5*10 = 17.0 を確認する 4: Pressure は 4.0*3 + 1.25*8 + 1.0*10 = 32.0 を確認する]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [失敗時は assert により異常終了する]
// }
void test_mode_weights() {
    near(readiness_value(VersusMode::Defense, 3, 8, 10), 5.0);
    near(readiness_value(VersusMode::Neutral, 3, 8, 10), 17.0);
    near(readiness_value(VersusMode::Pressure, 3, 8, 10), 32.0);
}

// {
//   責務: [test_defense_ignores_perfect_clear: 防御では PC の値が結果に影響しないことを確認する]
//   処理: [1: PC を 0 と 1000 で評価する 2: 両方の結果が一致することを確認する]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [失敗時は assert により異常終了する]
// }
void test_defense_ignores_perfect_clear() {
    const double low = readiness_value(VersusMode::Defense, 3, 8, 0);
    const double high = readiness_value(VersusMode::Defense, 3, 8, 1000);
    near(low, 5.0);
    near(high, 5.0);
    near(low, high);
}

// {
//   責務: [test_negative_inputs: 負の入力が std::invalid_argument になることを確認する]
//   処理: [1: attack_base、tspin、pc をそれぞれ負にして例外を確認する 2: 3モードとも同じく拒否されることを確認する]
//   引数: [なし]
//   戻り値: [なし]
//   副作用: [失敗時は assert により異常終了する]
// }
void test_negative_inputs() {
    expect_invalid(VersusMode::Defense, -1, 0, 0);
    expect_invalid(VersusMode::Neutral, 0, -1, 0);
    expect_invalid(VersusMode::Pressure, 0, 0, -1);
    expect_invalid(VersusMode::Defense, -1, -1, -1);
    expect_invalid(VersusMode::Neutral, -5, 2, 3);
    expect_invalid(VersusMode::Pressure, 2, -5, 3);
    expect_invalid(VersusMode::Pressure, 2, 3, -5);
}

} // namespace

// {
//   責務: [main: readiness_value のテストをまとめて実行する]
//   処理: [1: モード別の重みの期待値を確認する 2: 防御での PC 不影響を確認する 3: 負の入力の例外を確認する]
//   引数: [なし]
//   戻り値: [0。失敗時は assert により異常終了する]
//   副作用: [なし]
// }
int main() {
    test_mode_weights();
    test_defense_ignores_perfect_clear();
    test_negative_inputs();
    return 0;
}
