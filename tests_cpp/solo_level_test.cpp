#include "kadoka/tetris/solo_level.hpp"

#include <cassert>
#include <stdexcept>

using namespace kadoka::tetris;

// {
//   責務: [main: 単独モードのレベル式（level = 1 + lines / 10、仮定・未検証）を代表値で照合する]
//   処理: [1: 0 行でレベル 1 を確認する 2: 境界の 9 行と 10 行を確認する 3: 大きい値を確認する 4: 負の値を拒否する]
//   引数: [なし]
//   戻り値: [全assertが成立すれば0]
// }
int main() {
    // 0 行はレベル 1（仮定の式）。
    assert(solo_level_for_lines(0) == 1);
    // 9 行はまだレベル 1、10 行でレベル 2 に上がる（仮定の式）。
    assert(solo_level_for_lines(9) == 1);
    assert(solo_level_for_lines(10) == 2);
    // 19 行はレベル 2、20 行でレベル 3（仮定の式）。
    assert(solo_level_for_lines(19) == 2);
    assert(solo_level_for_lines(20) == 3);
    // 大きい値: 1000 行でレベル 101。
    assert(solo_level_for_lines(1000) == 101);

    // 負の値は std::invalid_argument を投げる。
    bool threw = false;
    try {
        (void)solo_level_for_lines(-1);
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    assert(threw);

    return 0;
}
