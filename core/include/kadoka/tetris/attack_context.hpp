#pragma once

namespace kadoka::tetris {

/*
{
  "責務": { "TSpinKind": "ライン消去時に判定された T-Spin の種類を表す" },
  "処理": ["none は T-Spin なし", "mini は T-Spin mini", "normal は通常の T-Spin"],
  "補足": ["旧版（Python）と既存の attack_for_clear には mini の区別がないため、mini も normal と同じ攻撃表を使う"]
}
*/
enum class TSpinKind {
    none,
    mini,
    normal,
};

/*
{
  "責務": { "AttackContextInput": "攻撃量と状態遷移を求めるための消去結果と直前の状態をまとめる" },
  "処理": ["lines で消去行数を表す", "t_spin で T-Spin の種類を表す", "back_to_back で直前の B2B 状態を表す", "previous_combo で消去前の直前までの連続数を表す", "perfect_clear でパーフェクトクリアかを表す"],
  "フィールド": {
    "lines": "消去したライン数（0以上）",
    "t_spin": "T-Spin の種類",
    "back_to_back": "直前の消去時点で B2B が有効だったか",
    "previous_combo": "直前までの連続数（消去前。連続消去中でなければ 0）",
    "perfect_clear": "今回の消去でパーフェクトクリアになったか"
  },
  "副作用": "なし",
  "エラー": { "std::invalid_argument": "lines または previous_combo が負の値（resolve_attack_context で検査する）" },
  "補足": ["previous_combo は直前の状態（消去前）であり、今回の消去を含まない"]
}
*/
struct AttackContextInput {
    int lines{};
    TSpinKind t_spin{TSpinKind::none};
    bool back_to_back{};
    int previous_combo{};
    bool perfect_clear{};
};

/*
{
  "責務": { "AttackContextResult": "今回の消去による攻撃量と、次の手へ引き継ぐ状態をまとめる" },
  "処理": ["attack で相手へ送る攻撃量を表す", "next_combo で消去後のコンボ数を表す", "next_back_to_back で消去後の B2B 状態を表す"],
  "フィールド": {
    "attack": "相手へ送る攻撃量（attack_for_clear と同じ値）",
    "next_combo": "消去後の連続数（1 連目で 1）。コンボの x は next_combo - 1。消去なしなら 0",
    "next_back_to_back": "次の手に引き継ぐ B2B 状態"
  },
  "副作用": "なし",
  "エラー": "なし",
  "補足": ["next_combo は attack_for_clear の combo 引数に渡す値と同じ意味（1 連目は 1）"]
}
*/
struct AttackContextResult {
    int attack{};
    int next_combo{};
    bool next_back_to_back{};
};

/*
{
  "責務": { "resolve_attack_context": "消去結果と直前の状態から攻撃量と次のコンボ・B2B 状態を決定的に求める" },
  "処理": [
    "lines と previous_combo の負値を拒否する",
    "消去ありなら next_combo を previous_combo + 1、消去なしなら 0 とする",
    "attack_for_clear を next_combo と B2B 判定込みで呼び、攻撃量を求める",
    "難しい消去（4ライン以上、または T-Spin で消去）があれば next_back_to_back を true にする",
    "消去があり難しい消去がなければ next_back_to_back を false にする",
    "消去がなければ B2B 状態を変えない"
  ],
  "引数": { "input": "消去結果と直前の状態（AttackContextInput）" },
  "戻り値": { "result": "攻撃量と次のコンボ数・次の B2B 状態（AttackContextResult）" },
  "副作用": "なし（純関数）",
  "エラー": { "std::invalid_argument": "lines または previous_combo が負の値" },
  "補足": ["GameState::lock の combo・back_to_back_active の遷移と同じ規則を使う", "乱数や外部状態は使わない"]
}
*/
[[nodiscard]] AttackContextResult resolve_attack_context(const AttackContextInput& input);

} // namespace kadoka::tetris
