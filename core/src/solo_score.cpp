#include "kadoka/tetris/solo_score.hpp"

#include <cstdint>
#include <limits>
#include <stdexcept>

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
    "combo": "継続中のコンボ数（0 以上）。最初の消去は 0",
    "perfect_clear": "パーフェクトクリア（全消し）か"
  },
  "戻り値": { "score": "この消去で加算する単独モードの得点（int）" },
  "エラー": {
    "std::invalid_argument": "入力の組み合わせが規則外のとき",
    "std::out_of_range": "得点が int の範囲を超えるとき"
  },
  "補足": ["未検証の値（T-Spin Quad 2600、全消し 3500）を含む。詳細はヘッダの説明を参照", "乱数や外部状態は使わない"]
}
*/
int solo_score_for_clear(int lines, bool t_spin, bool mini, bool back_to_back, int combo, bool perfect_clear) {
    // 規則外の入力は例外で拒否する。
    if (lines < 0 || lines > 4) {
        throw std::invalid_argument("lines must be in 0..4");
    }
    if (combo < 0) {
        throw std::invalid_argument("combo must be nonnegative");
    }
    if (mini && !t_spin) {
        throw std::invalid_argument("mini requires t_spin");
    }
    if (mini && lines >= 3) {
        throw std::invalid_argument("mini T-Spin has no triple or quad");
    }
    if (perfect_clear && lines == 0) {
        throw std::invalid_argument("perfect clear requires lines > 0");
    }

    // 基本得点。mini は 0 ライン/Single/Double の順に 100/200/400。
    std::int64_t base = 0;
    if (t_spin && mini) {
        switch (lines) {
        case 0:
            base = 100;
            break;
        case 1:
            base = 200;
            break;
        default:
            base = 400;
            break; // lines == 2
        }
    } else if (t_spin) {
        // T-Spin の基本表。T-Spin Quad 2600 は未検証（ユーザー指定の値）。
        switch (lines) {
        case 0:
            base = 400;
            break;
        case 1:
            base = 800;
            break;
        case 2:
            base = 1200;
            break;
        case 3:
            base = 1600;
            break;
        default:
            base = 2600;
            break; // lines == 4（未検証）
        }
    } else {
        // 通常消去の基本表。
        switch (lines) {
        case 0:
            base = 0;
            break;
        case 1:
            base = 100;
            break;
        case 2:
            base = 300;
            break;
        case 3:
            base = 500;
            break;
        default:
            base = 800;
            break; // lines == 4（Quad）
        }
    }

    // 難しい消去は T-Spin で 1 ライン以上、または Quad。
    const bool difficult = (t_spin && lines > 0) || lines == 4;
    // B2B の難しい消去は基本得点を 1.5 倍する。基本得点はすべて 100 の倍数なので割り切れる。
    if (difficult && back_to_back) {
        base = base * 3 / 2;
    }

    std::int64_t score = base;
    // コンボ加算は lines > 0 のときだけ 50 * combo を加える。
    if (lines > 0) {
        score += std::int64_t{50} * static_cast<std::int64_t>(combo);
    }
    // 全消し（PC）加算は固定 3500（未検証）。
    if (perfect_clear) {
        score += 3500;
    }

    // 戻り値は int のため、範囲外なら例外で通知する。
    if (score > std::numeric_limits<int>::max()) {
        throw std::out_of_range("solo score exceeds int range");
    }
    return static_cast<int>(score);
}

} // namespace kadoka::tetris
