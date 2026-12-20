#include "kadoka/tetris/search_profile.hpp"

namespace kadoka::tetris {

/*
{
  "責務": { "search_profile_for": "CPUの強さから探索プロファイルを返す" },
  "処理": [
    "強さに応じた深さと行動間隔を選ぶ",
    "先読み割引率は全段階で 0.35 とする"
  ],
  "引数": { "s": "CPUの強さの段階" },
  "戻り値": { "SearchProfile": "段階に対応する探索プロファイル" },
  "副作用": "なし",
  "エラー": "定義外の列挙値は Hard と同じ値になる",
  "補足": ["旧Python版の値をそのまま移している"]
}
*/
SearchProfile search_profile_for(CpuStrength s) {
    // 段階ごとの深さと行動間隔。割引率は共通の 0.35
    constexpr double kLookaheadDiscount = 0.35;
    switch (s) {
        case CpuStrength::Easy:
            return SearchProfile{1, 6, kLookaheadDiscount};
        case CpuStrength::Normal:
            return SearchProfile{2, 3, kLookaheadDiscount};
        case CpuStrength::Hard:
            break;
    }
    return SearchProfile{3, 1, kLookaheadDiscount};
}

/*
{
  "責務": { "is_valid_search_depth": "探索の深さが有効な範囲（1以上）かを判定する" },
  "処理": ["depth が 1 以上かを比較して返す"],
  "引数": { "depth": "検査する探索の深さ" },
  "戻り値": { "valid": "1 以上なら true" },
  "副作用": "なし",
  "エラー": "例外は送出しない",
  "補足": ["旧Python版の検査条件に対応する"]
}
*/
bool is_valid_search_depth(int depth) {
    // 1 未満は旧版と同じく無効とする
    return depth >= 1;
}

}  // namespace kadoka::tetris
