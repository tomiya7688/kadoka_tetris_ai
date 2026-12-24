#include "kadoka/tetris/search_profile.hpp"

#include <cassert>

using namespace kadoka::tetris;

// {
//   責務: [main: 探索プロファイルの3段階の値・割引率・探索深さの検査を検証する]
//   処理: [1: 3段階それぞれの深さと行動間隔を検証する 2: 割引率が 0.35 であることを検証する 3: is_valid_search_depth の境界を検証する 4: 段階ごとの探索深さが有効と判定されることを検証する]
//   引数: [なし]
//   戻り値: [全assertが成立すれば0]
// }
int main() {
    // 段階ごとの値: 旧Python版と同じ深さと行動間隔になる
    {
        const SearchProfile easy = search_profile_for(CpuStrength::Easy);
        assert(easy.search_depth == 1);
        assert(easy.action_interval_ticks == 6);

        const SearchProfile normal = search_profile_for(CpuStrength::Normal);
        assert(normal.search_depth == 2);
        assert(normal.action_interval_ticks == 3);

        const SearchProfile hard = search_profile_for(CpuStrength::Hard);
        assert(hard.search_depth == 3);
        assert(hard.action_interval_ticks == 1);
    }

    // 先読み割引率: 全段階で 0.35
    {
        assert(search_profile_for(CpuStrength::Easy).lookahead_discount == 0.35);
        assert(search_profile_for(CpuStrength::Normal).lookahead_discount == 0.35);
        assert(search_profile_for(CpuStrength::Hard).lookahead_discount == 0.35);
    }

    // 探索深さの検査: 0 は無効、1 と 3 は有効
    {
        assert(!is_valid_search_depth(0));
        assert(is_valid_search_depth(1));
        assert(is_valid_search_depth(3));
        assert(!is_valid_search_depth(-1));
    }

    // 段階ごとの探索深さは、is_valid_search_depth で有効と判定される
    {
        assert(is_valid_search_depth(search_profile_for(CpuStrength::Easy).search_depth));
        assert(is_valid_search_depth(search_profile_for(CpuStrength::Normal).search_depth));
        assert(is_valid_search_depth(search_profile_for(CpuStrength::Hard).search_depth));
    }

    return 0;
}
