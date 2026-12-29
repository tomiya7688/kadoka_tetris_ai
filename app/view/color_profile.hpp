#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace kadoka::tetris::view {

/*
{
  "責務": { "Rgb": "1つの色を 0〜255 の r・g・b で保持する値型" },
  "フィールド": {
    "r": "赤の成分（0〜255）",
    "g": "緑の成分（0〜255）",
    "b": "青の成分（0〜255）"
  },
  "補足": ["SDL に依存しない", "#RRGGBB 形式の文字列と相互に対応づけられる"]
}
*/
struct Rgb {
    std::uint8_t r{};
    std::uint8_t g{};
    std::uint8_t b{};

    friend bool operator==(const Rgb& lhs, const Rgb& rhs) = default;
};

// 色設定で扱うミノの名前（I・O・T・S・Z・J・L）。添字はこの並び順で ColorProfile::piece_colors に対応する
inline constexpr std::array<std::string_view, 7> kPieceColorKeys{"I", "O", "T", "S", "Z", "J", "L"};

/*
{
  "責務": { "ColorProfile": "ミノ7種の表示色の表を保持する値型" },
  "フィールド": {
    "piece_colors": "ミノの色の表。添字は kPieceColorKeys の並び順（I・O・T・S・Z・J・L）"
  },
  "補足": ["既定値は default_color_profile() で得られる", "値の検証は load_color_profile_from_json で行う"]
}
*/
struct ColorProfile {
    std::array<Rgb, 7> piece_colors{};

    friend bool operator==(const ColorProfile& lhs, const ColorProfile& rhs) = default;
};

/*
{
  "責務": { "default_color_profile": "ミノ7種の既定の色の表を返す純関数" },
  "処理": ["I・O・T・S・Z・J・L の既定色を kPieceColorKeys の順に並べて返す"],
  "引数": {},
  "戻り値": { "profile": "既定色の表" },
  "副作用": { "なし": "外部状態を変更しない" },
  "補足": ["欠けた項目の補完に使う値と同じ"]
}
*/
[[nodiscard]] ColorProfile default_color_profile();

/*
{
  "責務": { "ColorProfileLoadResult": "色設定の読込結果（色の表と補完の理由）を保持する" },
  "フィールド": {
    "profile": "読み込んだ色の表（欠けた項目は既定色で補ってある）",
    "fallback_reasons": "既定色で補った項目ごとの理由（日本語）。補完が無ければ空"
  },
  "補足": ["未知の項目は無視され、理由には含まれない"]
}
*/
struct ColorProfileLoadResult {
    ColorProfile profile{};
    std::vector<std::string> fallback_reasons{};
};

/*
{
  "責務": { "load_color_profile_from_json": "JSON 文字列から色設定を読み、色の表を作る純関数" },
  "処理": [
    "parse_json で JSON を解析する",
    "ルートがオブジェクトであり、version が整数の 1 であることを確認する",
    "piece_colors が無ければ全ミノを既定色で補い、あればオブジェクトとして読む",
    "I・O・T・S・Z・J・L の各キーについて、無ければ既定色で補い、有れば #RRGGBB 形式として解釈する",
    "未知のキーは無視する"
  ],
  "引数": { "text": "色設定の JSON 文字列（UTF-8）。ファイルの読込は呼び出し側が行う" },
  "戻り値": { "result": "色の表と、既定色で補った理由の一覧" },
  "副作用": { "なし": "引数の文字列を読むだけで外部状態を変更しない" },
  "エラー": {
    "std::invalid_argument": "JSON が不正、ルートがオブジェクトでない、version が無い・整数でない・1 以外、piece_colors がオブジェクトでない、色が文字列でない・#RRGGBB 形式でない"
  },
  "補足": [
    "色は #RRGGBB（6桁の16進数、大文字小文字は不問）だけを受け付ける",
    "JSON の解析は core ではなく runtime/include の json_min を使う"
  ]
}
*/
[[nodiscard]] ColorProfileLoadResult load_color_profile_from_json(std::string_view text);

} // namespace kadoka::tetris::view
