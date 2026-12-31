#pragma once

namespace kadoka::tetris {

/*
{
  "責務": { "solo_score_for_clear": "単独モードの1回の消去による得点を求める（攻撃量とは別）" },
  "処理": ["lines の範囲（0〜4）と mini の組み合わせ（mini は t_spin 必須、mini の 3 ライン以上は不可）を検査する", "pc は lines > 0 のときだけ有効とする", "t_spin と mini と lines から基本得点を選ぶ", "難しい消去（T-Spin で 1 ライン以上、または Quad）かつ B2B なら基本得点を 1.5 倍する", "lines > 0 のときだけコンボ加算 50 * combo を加える", "pc なら全消し加算 3500 を加える"],
  "引数": {
    "lines": "消去したライン数（0〜4）",
    "t_spin": "T-Spin による消去か",
    "mini": "T-Spin Mini か（t_spin が true のときだけ有効）",
    "back_to_back": "直前の難しい消去が続いているか",
    "combo": "継続中のコンボ数（0 以上）。最初の消去は 0、続けて消すたびに 1 ずつ増える（未検証: 起点の定義は TetrisWiki の記述に合わせた解釈）",
    "perfect_clear": "パーフェクトクリア（全消し）か"
  },
  "戻り値": { "score": "この消去で加算する単独モードの得点（int）" },
  "エラー": {
    "std::invalid_argument": "lines が 0〜4 の範囲外、combo が負、mini かつ !t_spin、mini かつ lines >= 3、pc かつ lines == 0 のいずれか",
    "std::out_of_range": "得点が int の範囲を超える"
  },
  "補足": [
    "基本得点（TetrisWiki の Guideline 系の表と一致を確認した値）: 通常 0/100/300/500/800、T-Spin 0 ライン 400、T-Spin Mini 0 ライン 100・Single 200・Double 400（Mini の 100/200/400 は 0 ライン/Single/Double に対応）、T-Spin Single 800・Double 1200・Triple 1600",
    "未検証: T-Spin Quad 2600 はユーザー指定の値で、出典では確認できていない",
    "未検証: 全消し（PC）3500 はユーザー指定の固定値。TetrisWiki の PC 表（Single 800 / Double 1200 / Triple 1800 / Quad 2000 × level、B2B Quad 3200）とは異なるため、TETR.IO 単独モードの値は未確認",
    "未検証: TETR.IO の単独モード固有の値は未確認。レベル係数は使わない（レベル 1 固定の前提）",
    "B2B の倍率は難しい消去にだけ掛け、コンボ加算と PC 加算には掛けない（TetrisWiki の記述に従う）",
    "乱数や外部状態は使わない"
  ]
}
*/
[[nodiscard]] int solo_score_for_clear(int lines, bool t_spin = false, bool mini = false, bool back_to_back = false,
                                       int combo = 0, bool perfect_clear = false);

} // namespace kadoka::tetris
