#include "kadoka/tetris/attack_context.hpp"

#include "kadoka/tetris/attack_rules.hpp"

#include <stdexcept>

namespace kadoka::tetris {

/*
{
  "責務": { "resolve_attack_context": "消去結果と直前の状態から攻撃量と次のコンボ・B2B 状態を決定的に求める" },
  "処理": [
    "lines と combo の負値を拒否する",
    "消去ありなら next_combo を combo + 1、消去なしなら 0 とする",
    "attack_for_clear を next_combo と B2B 判定込みで呼び、攻撃量を求める",
    "難しい消去（4ライン以上、または T-Spin で消去）があれば next_back_to_back を true にする",
    "消去があり難しい消去がなければ next_back_to_back を false にする",
    "消去がなければ B2B 状態を変えない"
  ],
  "引数": { "input": "消去結果と直前の状態（AttackContextInput）" },
  "戻り値": { "result": "攻撃量と次のコンボ数・次の B2B 状態（AttackContextResult）" },
  "副作用": "なし（純関数）",
  "エラー": { "std::invalid_argument": "lines または combo が負の値" },
  "補足": ["GameState::lock の combo・back_to_back_active の遷移と同じ規則を使う", "乱数や外部状態は使わない"]
}
*/
AttackContextResult resolve_attack_context(const AttackContextInput& input) {
    // 負の入力は攻撃表と同じく拒否する。
    if (input.lines < 0 || input.previous_combo < 0) {
        throw std::invalid_argument("lines and combo must be nonnegative");
    }

    const bool has_clear = input.lines > 0;
    const bool t_spin = input.t_spin != TSpinKind::none;

    // 消去があれば直前のコンボに 1 を足す。消去がなければコンボは途切れて 0 になる。
    const int next_combo = has_clear ? input.previous_combo + 1 : 0;

    // 攻撃表は mini と normal を区別しない（旧版と同じ値）。
    const int attack = attack_for_clear(input.lines, next_combo, input.back_to_back, t_spin, input.perfect_clear);

    // 難しい消去は 4 ライン以上、または T-Spin での消去。攻撃表の判定と同じ条件にする。
    const bool difficult_clear = input.lines >= 4 || (t_spin && has_clear);

    // 消去がない手は B2B 状態を保つ。消去がある手は難しい消去かどうかで決まる。
    bool next_back_to_back = input.back_to_back;
    if (difficult_clear) {
        next_back_to_back = true;
    } else if (has_clear) {
        next_back_to_back = false;
    }

    return AttackContextResult{attack, next_combo, next_back_to_back};
}

} // namespace kadoka::tetris
