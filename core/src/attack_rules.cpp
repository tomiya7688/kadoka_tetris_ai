#include "kadoka/tetris/attack_rules.hpp"

#include <algorithm>
#include <stdexcept>

namespace kadoka::tetris {

/*
{
  "責務": { "attack_for_clear": "ライン消去結果から決定的な攻撃量を求める" },
  "処理": ["lines と combo の負値を拒否する", "t_spin の有無で基本攻撃表を選ぶ", "B2Bの加算を判定して加える", "コンボ加算を lines > 0 のとき加える", "パーフェクトクリア加算を lines > 0 のとき加える"],
  "引数": {
    "lines": "消去したライン数（0以上）",
    "combo": "現在のコンボ数（0以上）",
    "back_to_back": "直前の難しい消去が続いているか",
    "t_spin": "T-Spin による消去か",
    "perfect_clear": "パーフェクトクリアか"
  },
  "戻り値": { "attack": "相手へ送る攻撃量" },
  "エラー": { "std::invalid_argument": "lines または combo が負の値" },
  "補足": ["Python の combat_rules.attack_for_clear と同じ式・同じ値を返す", "乱数や外部状態は使わない"]
}
*/
int attack_for_clear(
    int lines,
    int combo,
    bool back_to_back,
    bool t_spin,
    bool perfect_clear) {
    // 負の入力は Python の ValueError と同じく拒否する。
    if (lines < 0 || combo < 0) {
        throw std::invalid_argument("lines and combo must be nonnegative");
    }

    int base = 0;
    bool difficult_clear = false;
    if (t_spin) {
        // T-Spin の基本攻撃表。4ライン以上は 6 + (lines - 3)。
        switch (lines) {
            case 0: base = 0; break;
            case 1: base = 2; break;
            case 2: base = 4; break;
            case 3: base = 6; break;
            default: base = 6 + std::max(0, lines - 3); break;
        }
        difficult_clear = lines > 0;
    } else {
        // 通常消去の基本攻撃表。5ライン以上は 4 + (lines - 4)。
        switch (lines) {
            case 0: base = 0; break;
            case 1: base = 0; break;
            case 2: base = 1; break;
            case 3: base = 2; break;
            case 4: base = 4; break;
            default: base = 4 + std::max(0, lines - 4); break;
        }
        difficult_clear = lines >= 4;
    }

    // B2B は難しい消去が連続している時だけ 1 加算する。
    if (back_to_back && difficult_clear) {
        base += 1;
    }
    // コンボは 2 連目以降の分を加算する。
    if (lines > 0) {
        base += std::max(0, combo - 1);
    }
    // パーフェクトクリアの固定ボーナス。
    if (perfect_clear && lines > 0) {
        base += 10;
    }
    return base;
}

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
std::pair<int, int> cancel_attack(int incoming, int outgoing) {
    // 負の攻撃量は Python の ValueError と同じく拒否する。
    if (incoming < 0 || outgoing < 0) {
        throw std::invalid_argument("attack must be nonnegative");
    }
    // 相殺できる量は両者の小さい方。
    const int cancelled = std::min(incoming, outgoing);
    return {incoming - cancelled, outgoing - cancelled};
}

}  // namespace kadoka::tetris
