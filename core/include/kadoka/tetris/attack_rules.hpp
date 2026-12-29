#pragma once

#include <utility>

namespace kadoka::tetris {

/*
{
  "責務": { "attack_for_clear": "ライン消去結果から決定的な攻撃量を求める" },
  "処理": ["lines と combo の負値を拒否する", "mini は t_spin が true のときだけ有効とし、lines が 3 以上なら拒否する", "t_spin の有無で基本攻撃表を選ぶ（mini は Single 0・Double 1 の表）", "B2Bの加算を判定して加える", "コンボ加算を lines > 0 のとき加える", "パーフェクトクリア加算を lines > 0 のとき加える"],
  "引数": {
    "lines": "消去したライン数（0以上）",
    "combo": "消去後の連続数（1 連目で 1）。コンボの x は combo - 1",
    "back_to_back": "直前の難しい消去が続いているか",
    "t_spin": "T-Spin による消去か",
    "perfect_clear": "パーフェクトクリアか",
    "mini": "T-Spin Mini か（省略時は false。true のときは t_spin も true であること）"
  },
  "戻り値": { "attack": "相手へ送る攻撃量" },
  "エラー": { "std::invalid_argument": "lines または combo が負の値、mini かつ !t_spin、mini かつ lines >= 3 のいずれか" },
  "補足": ["Python の combat_rules.attack_for_clear と同じ式・同じ値を返す", "mini は旧版（Python）にない区別で、Mini の基本値（Single 0、Double 1）は TETR.IO 攻撃表の画像 2 件で確定した値", "mini を省略（false）したときの値は従来と同じ", "乱数や外部状態は使わない"]
}
*/
[[nodiscard]] int attack_for_clear(int lines, int combo = 0, bool back_to_back = false, bool t_spin = false,
                                   bool perfect_clear = false, bool mini = false);

/*
{
  "責務": { "cancel_attack": "受けるおじゃま攻撃と送る攻撃を相殺し、残りを返す" },
  "処理": ["incoming と outgoing の負値を拒否する", "小さい方の値を相殺量とする", "両者から相殺量を引いた残りを返す"],
  "引数": {
    "incoming": "受ける攻撃量（0以上）",
    "outgoing": "送る攻撃量（0以上）"
  },
  "戻り値": { "remaining": "{残りの incoming, 残りの outgoing}" },
  "エラー": { "std::invalid_argument": "incoming または outgoing が負の値" },
  "補足": ["Python の application/attack.cancel_attack と同じ意味を持つ"]
}
*/
[[nodiscard]] std::pair<int, int> cancel_attack(int incoming, int outgoing);

} // namespace kadoka::tetris
