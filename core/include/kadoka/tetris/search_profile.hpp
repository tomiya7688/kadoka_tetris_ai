#pragma once

namespace kadoka::tetris {

/*
{
  "責務": { "CpuStrength": "CPUの強さの段階（Easy・Normal・Hard）を表す" },
  "補足": [
    "旧Python版の強さ設定を値を変えずに移す",
    "値の意味は SearchProfile を参照する"
  ]
}
*/
enum class CpuStrength {
    Easy,
    Normal,
    Hard,
};

/*
{
  "責務": { "SearchProfile": "CPU探索の深さ・行動間隔・先読み割引率をひとまとめにして保持する" },
  "フィールド": {
    "search_depth": "探索の深さ（1以上）",
    "action_interval_ticks": "CPUが次の行動を決めるまでのtick数",
    "lookahead_discount": "先読みの評価に掛ける割引率"
  },
  "補足": [
    "値は search_profile_for で得る。純粋な値型で、副作用はない"
  ]
}
*/
struct SearchProfile {
    int search_depth;
    int action_interval_ticks;
    double lookahead_discount;
};

/*
{
  "責務": { "search_profile_for": "CPUの強さから探索プロファイルを返す" },
  "処理": [
    "Easy は深さ1・行動間隔6を返す",
    "Normal は深さ2・行動間隔3を返す",
    "Hard は深さ3・行動間隔1を返す",
    "いずれも先読み割引率は 0.35 とする"
  ],
  "引数": { "s": "CPUの強さの段階" },
  "戻り値": { "SearchProfile": "段階に対応する探索プロファイル" },
  "副作用": "なし",
  "エラー": "定義外の列挙値が渡された場合は Hard と同じ値を返す（既存の検証は行わない）",
  "補足": ["旧Python版の値をそのまま移している"]
}
*/
SearchProfile search_profile_for(CpuStrength s);

/*
{
  "責務": { "is_valid_search_depth": "探索の深さが有効な範囲（1以上）かを判定する" },
  "処理": ["depth が 1 以上なら true を返す", "1 未満なら false を返す"],
  "引数": { "depth": "検査する探索の深さ" },
  "戻り値": { "valid": "1 以上なら true" },
  "副作用": "なし",
  "エラー": "例外は送出しない",
  "補足": ["旧Python版が 'search_depth must be at least 1' で拒否する条件に対応する"]
}
*/
bool is_valid_search_depth(int depth);

}  // namespace kadoka::tetris
