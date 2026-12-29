#include "kadoka/tetris/attack_rules.hpp"

#include <cassert>
#include <limits>
#include <stdexcept>
#include <utility>

using namespace kadoka::tetris;

// {
//   責務: [main: Python の攻撃表・相殺テストと同じ期待値を検証する]
//   処理: [1: 攻撃表とコンボの期待値を確認する 2: T-Spin・B2B・PC の期待値を確認する 3: 相殺の期待値を確認する 4: 負値の拒否を確認する]
//   引数: [なし]
//   戻り値: [全assertが成立すれば0]
// }
int main() {
    // Python test_clear_table_and_combo の写し。基本表は変えず、コンボ倍率は新仕様の式で確認する。
    // 通常 4 ライン: base = 4、combo = 0 なので x = 0、倍率なしで 4。
    assert(attack_for_clear(4) == 4);
    // 通常 2 ライン: base = 1、combo = 3 なので x = 3 - 1 = 2。
    // base >= 1 かつ x >= 1 なので 1 * (4 + 2) / 4 = 6 / 4 = 1（整数の切り捨て）。
    assert(attack_for_clear(2, 3) == 1);

    // Python test_attack_table_supports_t_spin_b2b_combo_and_perfect_clear の写し。
    // T-Spin 1 ライン: base = 2、combo = 0 なので x = 0、倍率なしで 2。
    assert(attack_for_clear(1, 0, false, true) == 2);
    // T-Spin 2 ライン + B2B + combo 3: base = 4、難しい消去かつ B2B なので base = 4 + 1 = 5（倍率の前）。
    // x = 3 - 1 = 2、5 * (4 + 2) / 4 = 30 / 4 = 7（整数の切り捨て）。PC なし。
    assert(attack_for_clear(2, 3, true, true) == 7);
    // 通常 4 ライン + PC: base = 4、combo = 0 なので x = 0、倍率なしで 4。PC は倍率の後に +10 して 14。
    assert(attack_for_clear(4, 0, false, false, true) == 14);
    // 0 ライン: lines == 0 なので x = 0。base = 0 のままで 0。
    assert(attack_for_clear(0, 5) == 0);

    // 新仕様の追加確認。各値は下の式で手計算した。
    // 通常 2 ライン、combo 3: base = 1、x = 2、1 * (4 + 2) / 4 = 1。
    assert(attack_for_clear(2, 3) == 1);
    // 通常 4 ライン、combo 2: base = 4、x = 2 - 1 = 1、4 * (4 + 1) / 4 = 20 / 4 = 5。
    assert(attack_for_clear(4, 2) == 5);
    // 通常 1 ライン、combo 3: base = 0、x = 3 - 1 = 2。base = 0 かつ x >= 1 なので
    // floor(ln(1 + 1.25 * 2)) = floor(ln(3.5)) = floor(1.2528...) = 1。
    assert(attack_for_clear(1, 3) == 1);
    // 通常 4 ライン、combo 3、B2B、PC: base = 4、難しい消去かつ B2B で 5。
    // x = 3 - 1 = 2、5 * (4 + 2) / 4 = 30 / 4 = 7。PC は lines > 0 なので後から +10 して 17。
    assert(attack_for_clear(4, 3, true, false, true) == 17);

    // 大きなコンボ数の確認。combo = 40 なので x = 40 - 1 = 39、4 + x = 43。
    // 途中計算は long long で行うため、溢れずに下の手計算値と一致する。
    // 通常 1 ライン: base = 0、floor(ln(1 + 1.25 * 39)) = floor(ln(49.75)) = floor(3.907...) = 3。
    assert(attack_for_clear(1, 40) == 3);
    // 通常 2 ライン: base = 1、1 * 43 / 4 = 10（切り捨て）。
    assert(attack_for_clear(2, 40) == 10);
    // 通常 3 ライン: base = 2、2 * 43 / 4 = 86 / 4 = 21（切り捨て）。
    assert(attack_for_clear(3, 40) == 21);
    // 通常 4 ライン: base = 4、x = 39、4 * 43 / 4 = 43。
    assert(attack_for_clear(4, 40) == 43);
    // 通常 4 ライン + B2B: 難しい消去なので base = 5、5 * 43 / 4 = 215 / 4 = 53（切り捨て）。
    assert(attack_for_clear(4, 40, true, false, false) == 53);
    // T-Spin 1 ライン: base = 2、2 * 43 / 4 = 21。
    assert(attack_for_clear(1, 40, false, true, false) == 21);
    // T-Spin 3 ライン: base = 6、6 * 43 / 4 = 258 / 4 = 64（切り捨て）。
    assert(attack_for_clear(3, 40, false, true, false) == 64);
    // T-Spin 4 ライン + B2B: base = 7 に B2B で 8、8 * 43 / 4 = 344 / 4 = 86。
    assert(attack_for_clear(4, 40, true, true, false) == 86);
    // 通常 2 ライン + PC: base = 1、1 * 43 / 4 = 10。PC は倍率の後に +10 して 20。
    assert(attack_for_clear(2, 40, false, false, true) == 20);
    // 0 ライン: lines == 0 なので x = 0。combo が大きくても攻撃量は 0。
    assert(attack_for_clear(0, 40) == 0);

    // 整数の最大値に近いコンボ数でも溢れない。combo = INT_MAX なので x = INT_MAX - 1。
    // 通常 2 ライン: base = 1、(4 + x) = INT_MAX + 3 = 2^31 + 2、(2^31 + 2) / 4 = 2^29 = 536870912。
    assert(attack_for_clear(2, std::numeric_limits<int>::max()) == 536870912);

    // T-Spin Mini の基本値の確認（TETR.IO 攻撃表の画像 2 件で確定）。
    // Mini Single: base = 0、combo 0 なので x = 0、倍率なしで 0。
    assert(attack_for_clear(1, 0, false, true, false, true) == 0);
    // Mini Double: base = 1、combo 0 なので x = 0、倍率なしで 1。
    assert(attack_for_clear(2, 0, false, true, false, true) == 1);
    // Mini Single + B2B: 難しい消去なので base = 0 + 1 = 1（画像の B2B 1 の行と一致）。
    assert(attack_for_clear(1, 0, true, true, false, true) == 1);
    // Mini Double + B2B: base = 1 + 1 = 2（画像の B2B 1 の行と一致）。
    assert(attack_for_clear(2, 0, true, true, false, true) == 2);
    // Mini Double + combo 3: base = 1、x = 2、1 * (4 + 2) / 4 = 1（整数の切り捨て）。
    assert(attack_for_clear(2, 3, false, true, false, true) == 1);
    // Mini Double + combo 5 + PC: base = 1、x = 4、1 * 8 / 4 = 2。PC は倍率の後に +10 して 12。
    assert(attack_for_clear(2, 5, false, true, true, true) == 12);
    // Mini 0 ライン: 消去がないので 0。
    assert(attack_for_clear(0, 0, false, true, false, true) == 0);
    // mini の省略（false）は従来の T-Spin と同じ値（Single 2、Double 4）。
    assert(attack_for_clear(1, 0, false, true, false, false) == 2);
    assert(attack_for_clear(2, 0, false, true, false, false) == 4);
    // mini を省略した既定引数の呼び出しも、従来の T-Spin と同じ値（Double 4）。
    assert(attack_for_clear(2, 0, false, true) == 4);

    // Mini は T-Spin の一種なので、t_spin が false の mini は例外で拒否する。
    bool mini_without_spin_rejected = false;
    try {
        (void)attack_for_clear(1, 0, false, false, false, true);
    } catch (const std::invalid_argument&) {
        mini_without_spin_rejected = true;
    }
    assert(mini_without_spin_rejected);

    // Mini の Triple 以上は存在しないため、例外で拒否する。
    bool mini_triple_rejected = false;
    try {
        (void)attack_for_clear(3, 0, false, true, false, true);
    } catch (const std::invalid_argument&) {
        mini_triple_rejected = true;
    }
    assert(mini_triple_rejected);

    // Python test_cancel の写し。相殺後の残りの組を比較する。
    assert(cancel_attack(3, 1) == std::make_pair(2, 0));
    assert(cancel_attack(1, 3) == std::make_pair(0, 2));

    // 負の入力は例外で拒否する。
    bool attack_rejected = false;
    try {
        (void)attack_for_clear(-1);
    } catch (const std::invalid_argument&) {
        attack_rejected = true;
    }
    assert(attack_rejected);

    // combo が負の場合も例外で拒否する（lines は正常値のまま）。
    bool combo_rejected = false;
    try {
        (void)attack_for_clear(1, -1);
    } catch (const std::invalid_argument&) {
        combo_rejected = true;
    }
    assert(combo_rejected);

    bool cancel_rejected = false;
    try {
        (void)cancel_attack(-1, 0);
    } catch (const std::invalid_argument&) {
        cancel_rejected = true;
    }
    assert(cancel_rejected);

    return 0;
}
