#include "kadoka/tetris/attack_rules.hpp"

#include <cassert>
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
    // Python test_clear_table_and_combo の写し。
    assert(attack_for_clear(4) == 4);
    assert(attack_for_clear(2, 3) == 3);

    // Python test_attack_table_supports_t_spin_b2b_combo_and_perfect_clear の写し。
    assert(attack_for_clear(1, 0, false, true) == 2);
    assert(attack_for_clear(2, 3, true, true) == 7);
    assert(attack_for_clear(4, 0, false, false, true) == 14);
    assert(attack_for_clear(0, 5) == 0);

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

    bool cancel_rejected = false;
    try {
        (void)cancel_attack(-1, 0);
    } catch (const std::invalid_argument&) {
        cancel_rejected = true;
    }
    assert(cancel_rejected);

    return 0;
}
