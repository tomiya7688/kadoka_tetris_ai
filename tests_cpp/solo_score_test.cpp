#include "kadoka/tetris/solo_score.hpp"

#include <cassert>
#include <stdexcept>

using namespace kadoka::tetris;

// {
//   責務: [main: 単独モードの得点を代表的な組で手計算の値と照合する]
//   処理: [1: 通常消去の基本得点を確認する 2: T-Spin と Mini の基本得点を確認する 3: B2B の 1.5 倍を確認する 4: コンボ加算を確認する 5: 全消し加算を確認する 6: 規則外の入力を拒否する]
//   引数: [なし]
//   戻り値: [全assertが成立すれば0]
// }
int main() {
    // 通常 Single: 100。
    assert(solo_score_for_clear(1) == 100);
    // 通常 Double: 300、Triple: 500、Quad: 800。
    assert(solo_score_for_clear(2) == 300);
    assert(solo_score_for_clear(3) == 500);
    assert(solo_score_for_clear(4) == 800);

    // T-Spin Double（B2B なし、combo 0）: 1200。
    assert(solo_score_for_clear(2, true) == 1200);
    // T-Spin 0 ライン: 400。T-Spin Single: 800。
    assert(solo_score_for_clear(0, true) == 400);
    assert(solo_score_for_clear(1, true) == 800);

    // Mini: 0 ライン 100、Single 200、Double 400。
    assert(solo_score_for_clear(0, true, true) == 100);
    assert(solo_score_for_clear(1, true, true) == 200);
    assert(solo_score_for_clear(2, true, true) == 400);

    // B2B の Quad（combo 0）: 800 * 1.5 = 1200。
    assert(solo_score_for_clear(4, false, false, true) == 1200);
    // B2B でも難しくない Triple は 1.5 倍しない: 500。
    assert(solo_score_for_clear(3, false, false, true) == 500);
    // B2B の T-Spin Double（combo 1）: 1200 * 1.5 = 1800、コンボ加算 50 * 1 で 1850。
    assert(solo_score_for_clear(2, true, false, true, 1) == 1850);

    // コンボ 2 の Single: 基本 100 + コンボ加算 50 * 2 = 200。
    assert(solo_score_for_clear(1, false, false, false, 2) == 200);
    // コンボ 2 の Double: 基本 300 + 100 = 400。
    assert(solo_score_for_clear(2, false, false, false, 2) == 400);
    // 0 ライン（消去なし）ではコンボ加算しない: 0。
    assert(solo_score_for_clear(0, false, false, false, 2) == 0);
    // 消去なし・コンボ 0 でも得点は 0。
    assert(solo_score_for_clear(0) == 0);

    // コンボ 3 の Single: 基本 100 + コンボ加算 50 * 3 = 250。
    assert(solo_score_for_clear(1, false, false, false, 3) == 250);
    // コンボ 3 の Quad（B2B）: 基本 800 * 1.5 = 1200 + コンボ加算 50 * 3 = 1350。
    assert(solo_score_for_clear(4, false, false, true, 3) == 1350);

    // 全消し（PC）の Single（combo 0）: 基本 100 + 全消し 3500 = 3600。
    assert(solo_score_for_clear(1, false, false, false, 0, true) == 3600);
    // 全消し（PC）の Quad（B2B、combo 0）: 基本 1200（B2B 後）+ 全消し 3500 = 4700。
    assert(solo_score_for_clear(4, false, false, true, 0, true) == 4700);
    // 全消し（PC）の Single（combo 2）: 基本 100 + コンボ加算 50 * 2 + 全消し 3500 = 3700。
    assert(solo_score_for_clear(1, false, false, false, 2, true) == 3700);

    // 規則外の入力は例外で拒否する。
    bool rejected = false;
    try {
        static_cast<void>(solo_score_for_clear(5));
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    assert(rejected);

    rejected = false;
    try {
        static_cast<void>(solo_score_for_clear(1, false, false, false, -1));
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    assert(rejected);

    rejected = false;
    try {
        static_cast<void>(solo_score_for_clear(1, false, true));
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    assert(rejected);

    rejected = false;
    try {
        static_cast<void>(solo_score_for_clear(0, false, false, false, 0, true));
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    assert(rejected);

    // 負のライン数は拒否する。
    rejected = false;
    try {
        static_cast<void>(solo_score_for_clear(-1));
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    assert(rejected);

    // T-Spin Mini の Triple は規則外で拒否する。
    rejected = false;
    try {
        static_cast<void>(solo_score_for_clear(3, true, true));
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    assert(rejected);

    return 0;
}
