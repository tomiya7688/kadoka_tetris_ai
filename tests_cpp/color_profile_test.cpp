#include "view/color_profile.hpp"

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>
#include <string>

using kadoka::tetris::view::ColorProfile;
using kadoka::tetris::view::default_color_profile;
using kadoka::tetris::view::load_color_profile_from_json;
using kadoka::tetris::view::Rgb;

namespace {

// 失敗時に理由を出して非0で終了する検査関数
void check(bool condition, const char* message) {
    if (!condition) {
        std::fprintf(stderr, "失敗: %s\n", message);
        std::exit(1);
    }
}

// {
//   責務: [throws_invalid_argument: 与えた処理が std::invalid_argument を投げるかを調べる]
//   処理: [1: 処理を実行する 2: std::invalid_argument を捕まえたら true を返す 3: 例外が無い、または別の例外なら false を返す]
//   引数: [f: 実行する処理]
//   戻り値: [std::invalid_argument が投げられたら true]
//   副作用: [なし]
//   エラー: [なし。例外は捕まえて判定に使う]
// }
template <typename F> bool throws_invalid_argument(F&& f) {
    try {
        [[maybe_unused]] const auto discarded = f();
    } catch (const std::invalid_argument&) {
        return true;
    } catch (...) {
        return false;
    }
    return false;
}

// {
//   責務: [same_rgb: 2つの色が同じ成分かを比べる]
//   処理: [r・g・b をそれぞれ比べる]
//   引数: [lhs・rhs: 比べる色]
//   戻り値: [全成分が一致すれば true]
//   副作用: [なし]
//   エラー: [なし]
// }
bool same_rgb(const Rgb& lhs, const Rgb& rhs) {
    return lhs.r == rhs.r && lhs.g == rhs.g && lhs.b == rhs.b;
}

} // namespace

// {
//   責務: [main: 色設定の JSON 読込の正常系・補完・未知の項目・version・不正な色を検証する]
//   処理: [1: 正常な JSON を検証する 2: 欠けた項目の補完を検証する 3: 未知の項目の無視を検証する 4: version の違いを検証する 5: 不正な色の拒否を検証する]
//   引数: [なし]
//   戻り値: [全検査が成立すれば 0]
//   副作用: [標準エラーへ失敗理由を出力する]
//   エラー: [検査が失敗すれば 1 で終了する]
// }
int main() {
    // 正常: 7種すべての色を読み、理由は空になる
    {
        const auto result = load_color_profile_from_json(
            R"({"version":1,"piece_colors":{"I":"#00FFFF","O":"#FFFF00","T":"#AA00FF","S":"#00FF00","Z":"#FF0000","J":"#0000FF","L":"#FF7F00"}})");
        check(result.fallback_reasons.empty(), "正常な入力で補完の理由が出た");
        check(same_rgb(result.profile.piece_colors[0], Rgb{0x00, 0xFF, 0xFF}), "I の色が違う");
        check(same_rgb(result.profile.piece_colors[1], Rgb{0xFF, 0xFF, 0x00}), "O の色が違う");
        check(same_rgb(result.profile.piece_colors[2], Rgb{0xAA, 0x00, 0xFF}), "T の色が違う");
        check(same_rgb(result.profile.piece_colors[3], Rgb{0x00, 0xFF, 0x00}), "S の色が違う");
        check(same_rgb(result.profile.piece_colors[4], Rgb{0xFF, 0x00, 0x00}), "Z の色が違う");
        check(same_rgb(result.profile.piece_colors[5], Rgb{0x00, 0x00, 0xFF}), "J の色が違う");
        check(same_rgb(result.profile.piece_colors[6], Rgb{0xFF, 0x7F, 0x00}), "L の色が違う");
    }

    // 正常: 小文字の16進数も受け付ける
    {
        const auto result = load_color_profile_from_json(R"({"version":1,"piece_colors":{"I":"#abcdef"}})");
        check(same_rgb(result.profile.piece_colors[0], Rgb{0xAB, 0xCD, 0xEF}), "小文字の16進数を読めない");
    }

    // 欠けた項目: 指定の無いミノは既定色になり、理由が残る
    {
        const auto result = load_color_profile_from_json(R"({"version":1,"piece_colors":{"I":"#101010"}})");
        const ColorProfile defaults = default_color_profile();
        check(same_rgb(result.profile.piece_colors[0], Rgb{0x10, 0x10, 0x10}), "指定した I の色が違う");
        for (std::size_t i = 1; i < result.profile.piece_colors.size(); ++i) {
            check(same_rgb(result.profile.piece_colors[i], defaults.piece_colors[i]),
                  "欠けた項目が既定色で補われていない");
        }
        check(result.fallback_reasons.size() == 6, "欠けた項目の理由の数が違う");
    }

    // 欠けた項目: piece_colors 自体が無ければ全ミノが既定色になる
    {
        const auto result = load_color_profile_from_json(R"({"version":1})");
        check(result.profile == default_color_profile(), "piece_colors が無いとき既定色になっていない");
        check(result.fallback_reasons.size() == 7, "piece_colors が無いときの理由の数が違う");
    }

    // 未知の項目: 未知のミノ名とルートの未知キーは無視される
    {
        const auto result = load_color_profile_from_json(
            R"({"version":1,"extra":[1,2],"piece_colors":{"X":"#123456","I":"#00FFFF","O":"#FFFF00","T":"#AA00FF","S":"#00FF00","Z":"#FF0000","J":"#0000FF","L":"#FF7F00","Q":"zzz"}})");
        check(result.fallback_reasons.empty(), "未知の項目で補完の理由が出た");
        check(result.profile == default_color_profile(), "未知の項目が色の表に影響した");
    }

    // version: 1 以外、version の欠落、整数でない version は拒否する
    {
        check(
            throws_invalid_argument([] { return load_color_profile_from_json(R"({"version":2,"piece_colors":{}})"); }),
            "version 2 が拒否されない");
        check(throws_invalid_argument([] { return load_color_profile_from_json(R"({"version":0})"); }),
              "version 0 が拒否されない");
        check(throws_invalid_argument([] { return load_color_profile_from_json(R"({"piece_colors":{}})"); }),
              "version の欠落が拒否されない");
        check(throws_invalid_argument([] { return load_color_profile_from_json(R"({"version":"1"})"); }),
              "文字列の version が拒否されない");
    }

    // 不正な色: 形式違い、16進数でない文字、非文字列は拒否する
    {
        check(throws_invalid_argument(
                  [] { return load_color_profile_from_json(R"({"version":1,"piece_colors":{"I":"#GGGGGG"}})"); }),
              "16進数でない色が拒否されない");
        check(throws_invalid_argument(
                  [] { return load_color_profile_from_json(R"({"version":1,"piece_colors":{"I":"#FFF"}})"); }),
              "短縮形が拒否されない");
        check(throws_invalid_argument(
                  [] { return load_color_profile_from_json(R"({"version":1,"piece_colors":{"I":"00FFFF"}})"); }),
              "先頭の # が無い色が拒否されない");
        check(throws_invalid_argument(
                  [] { return load_color_profile_from_json(R"({"version":1,"piece_colors":{"I":"#00FFFF00"}})"); }),
              "桁数が多い色が拒否されない");
        check(throws_invalid_argument(
                  [] { return load_color_profile_from_json(R"({"version":1,"piece_colors":{"I":123}})"); }),
              "数値の色が拒否されない");
        check(throws_invalid_argument(
                  [] { return load_color_profile_from_json(R"({"version":1,"piece_colors":{"I":null}})"); }),
              "null の色が拒否されない");
    }

    // 構造の不正: ルートがオブジェクトでない、piece_colors がオブジェクトでない、JSON が壊れている
    {
        check(throws_invalid_argument([] { return load_color_profile_from_json("[1,2]"); }),
              "ルートが配列のとき拒否されない");
        check(
            throws_invalid_argument([] { return load_color_profile_from_json(R"({"version":1,"piece_colors":[]})"); }),
            "piece_colors が配列のとき拒否されない");
        check(throws_invalid_argument([] { return load_color_profile_from_json(R"({"version":1,)"); }),
              "壊れた JSON が拒否されない");
    }

    std::puts("color_profile_test: 全検査に成功しました");
    return 0;
}
