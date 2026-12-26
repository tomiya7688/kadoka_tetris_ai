#pragma once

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
  "補足": [
    "式は level = 1 + lines / 10 の仮定（未検証）。根拠: TetrisWiki の Guideline は「レベルは消去行数でのみ上がる。必要行数はゲームごとに異なる」と述べるだけで、10 行ごとの具体値は書かれていない。NES 系の記述は「後段では 10 行ごとに 1 上がる」だが、開始レベルと式が Guideline 系と一致するかは未確認",
    "未検証: TETR.IO の単独モードでレベルが消去行数から決まるか、また式が同じかは確認できていない。本関数は単独モードの仕様確定までの暫定式",
    "乱数や外部状態は使わない"
  ]
}
*/
[[nodiscard]] int solo_level_for_lines(int lines);

}  // namespace kadoka::tetris
