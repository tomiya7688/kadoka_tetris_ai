#include "kadoka/tetris/solo_level.hpp"

#include <stdexcept>

namespace kadoka::tetris {

/*
{
  "責務": { "solo_level_for_lines": "単独モードの現在レベルを、累計の消去行数から求める" },
  "処理": ["lines が負なら std::invalid_argument を投げる", "レベルは 1 から始まり、消去行数 10 ごとに 1 上がる（整数除算）"],
  "引数": {
    "lines": "累計の消去行数（0 以上）"
  },
  "戻り値": { "level": "現在のレベル（int、lines = 0 のとき 1）" },
  "エラー": {
    "std::invalid_argument": "lines が負のとき"
  },
  "補足": ["式は level = 1 + lines / 10 の仮定（未検証）。詳細はヘッダの説明を参照", "乱数や外部状態は使わない"]
}
*/
int solo_level_for_lines(int lines) {
    // 負の消去行数は規則外のため例外で拒否する。
    if (lines < 0) {
        throw std::invalid_argument("lines must be >= 0");
    }
    // 10 行ごとに 1 上がる。int の最大値でも加算がオーバーフローしないため検査は不要。
    return 1 + lines / 10;
}

}  // namespace kadoka::tetris
