#include "kadoka/tetris/attack_rules.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace kadoka::tetris {

/*
{
  "責務": { "attack_for_clear": "ライン消去結果から決定的な攻撃量を求める" },
  "処理": ["lines と combo の負値を拒否する", "mini は t_spin が true のときだけ有効とし、lines が 3 以上なら拒否する", "t_spin の有無で基本攻撃表を選ぶ（mini は Single 0・Double 1 の表）", "難しい消去かつ B2B なら base に 1 加算する（倍率の前）", "lines > 0 のとき x = combo - 1（それ以外は 0）を求める", "x = 0 なら base をそのまま攻撃量とする", "base >= 1 かつ x >= 1 なら base * (4 + x) / 4 を整数の切り捨てで求める", "base = 0 かつ x >= 1 なら floor(ln(1 + 1.25 * x)) を求める", "perfect_clear かつ lines > 0 なら倍率の後に 10 を加える"],
  "引数": {
    "lines": "消去したライン数（0以上）",
    "combo": "現在のコンボ数（0以上）",
    "back_to_back": "直前の難しい消去が続いているか",
    "t_spin": "T-Spin による消去か",
    "perfect_clear": "パーフェクトクリアか",
    "mini": "T-Spin Mini か（省略時は false。true のときは t_spin も true であること）"
  },
  "戻り値": { "attack": "相手へ送る攻撃量" },
  "エラー": { "std::invalid_argument": "lines または combo が負の値、mini かつ !t_spin、mini かつ lines >= 3 のいずれか" },
  "補足": ["旧版（Python）とは式が異なる。攻撃量は TETR.IO の式（コンボ倍率、B2B は倍率の前、PC は倍率の後）に寄せた。基本表は未検証の仮の値", "mini の基本値（Single 0、Double 1）は TETR.IO 攻撃表の画像 2 件で確定した値。旧版にない区別", "乱数や外部状態は使わない"]
}
*/
int attack_for_clear(int lines, int combo, bool back_to_back, bool t_spin, bool perfect_clear, bool mini) {
    // 負の入力は Python の ValueError と同じく拒否する。
    if (lines < 0 || combo < 0) {
        throw std::invalid_argument("lines and combo must be nonnegative");
    }
    // Mini は T-Spin の一種であり、Triple 以上の Mini は存在しないため拒否する。
    if (mini && !t_spin) {
        throw std::invalid_argument("mini requires t_spin");
    }
    if (mini && lines >= 3) {
        throw std::invalid_argument("mini T-Spin has no triple or quad");
    }

    int base = 0;
    bool difficult_clear = false;
    if (mini) {
        // T-Spin Mini の基本攻撃表。Single は 0、Double は 1（TETR.IO 攻撃表の画像 2 件で確定）。
        switch (lines) {
        case 0:
            base = 0;
            break;
        case 1:
            base = 0;
            break;
        default:
            base = 1;
            break;
        }
        difficult_clear = lines > 0;
    } else if (t_spin) {
        // T-Spin の基本攻撃表。4ライン以上は 6 + (lines - 3)。
        switch (lines) {
        case 0:
            base = 0;
            break;
        case 1:
            base = 2;
            break;
        case 2:
            base = 4;
            break;
        case 3:
            base = 6;
            break;
        default:
            base = 6 + std::max(0, lines - 3);
            break;
        }
        difficult_clear = lines > 0;
    } else {
        // 通常消去の基本攻撃表。5ライン以上は 4 + (lines - 4)。
        switch (lines) {
        case 0:
            base = 0;
            break;
        case 1:
            base = 0;
            break;
        case 2:
            base = 1;
            break;
        case 3:
            base = 2;
            break;
        case 4:
            base = 4;
            break;
        default:
            base = 4 + std::max(0, lines - 4);
            break;
        }
        difficult_clear = lines >= 4;
    }

    // B2B は難しい消去が連続している時だけ、倍率の前の base に 1 加算する。
    if (back_to_back && difficult_clear) {
        base += 1;
    }
    // コンボ指数 x。消去がない時は 0、1 連目は combo = 1 なので x = 0。
    const int x = lines > 0 ? std::max(0, combo - 1) : 0;

    // 倍率を掛けた攻撃量を求める。
    int attack = base;
    if (x == 0) {
        // コンボなしなら base をそのまま使う。
        attack = base;
    } else if (base >= 1) {
        // 整数演算で base * (4 + x) / 4 を切り捨てる。途中計算は long long で行う。
        const long long scaled = static_cast<long long>(base) * (4LL + static_cast<long long>(x)) / 4LL;
        attack = static_cast<int>(scaled);
    } else {
        // base が 0 の時だけ対数で求める。床関数で切り捨てる。
        const double value = std::log(1.0 + 1.25 * static_cast<double>(x));
        attack = static_cast<int>(std::floor(value));
    }

    // パーフェクトクリアの固定ボーナスは倍率の後に加える。
    if (perfect_clear && lines > 0) {
        attack += 10;
    }
    return attack;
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

} // namespace kadoka::tetris
