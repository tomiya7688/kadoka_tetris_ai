#include "kadoka/tetris/runtime/cpu_config.hpp"

#include <cassert>
#include <stdexcept>
#include <string>

using namespace kadoka::tetris::runtime;

namespace {

// 旧版 standard_cpu.json の既定内容（空白なし）
constexpr const char* kDefaultJson =
    R"({"version":1,"weights":{"cleared_lines":3.0,"aggregate_height":-0.35,"max_height":-0.45,"holes":-7.0,"covered_hole_cells":-1.25,"bumpiness":-0.25}})";

/*
{
  "責務": { "is_rejected": "与えられたJSON文字列が parse_cpu_config で invalid_argument により拒否されるかを返す" },
  "処理": ["parse_cpu_config を呼ぶ", "invalid_argument が投げられたら true を返す", "正常に読めたら false を返す"],
  "引数": { "json_text": "検証するJSON文字列" },
  "戻り値": { "rejected": "拒否されたら true" }
}
*/
bool is_rejected(const std::string& json_text) {
    try {
        (void)parse_cpu_config(json_text);
    } catch (const std::invalid_argument&) {
        return true;
    }
    return false;
}

} // namespace

// {
//   責務: [main: cpu_config の既定往復・カスタム読込・検証違反の拒否を検証する]
//   処理: [1: 既定値の往復を検証する 2: カスタム重みの読込を検証する 3: 検証違反の拒否を検証する]
//   引数: [なし]
//   戻り値: [全assertが成立すれば0]
// }
int main() {
    // 既定値の往復: 既定JSONを読んだ結果が default_cpu_config と一致し、書き出すと同じ文字列になる
    {
        const CpuConfig parsed = parse_cpu_config(kDefaultJson);
        const CpuConfig expected = default_cpu_config();
        assert(parsed.version == 1);
        assert(parsed.weights.cleared_lines == expected.weights.cleared_lines);
        assert(parsed.weights.aggregate_height == expected.weights.aggregate_height);
        assert(parsed.weights.max_height == expected.weights.max_height);
        assert(parsed.weights.holes == expected.weights.holes);
        assert(parsed.weights.covered_hole_cells == expected.weights.covered_hole_cells);
        assert(parsed.weights.bumpiness == expected.weights.bumpiness);
        assert(serialize_cpu_config(default_cpu_config()) == kDefaultJson);
        assert(serialize_cpu_config(parse_cpu_config(kDefaultJson)) == kDefaultJson);
    }

    // カスタム重みの読込: 空白と整数表記を含み、順序を変えても読め、書き出しで旧版の並びになる
    {
        // キーの順序を変え、整数・小数・空白を混ぜた入力
        const std::string shuffled =
            R"( { "weights" : { "bumpiness": 0, "covered_hole_cells": -2, "holes": -5.5, "max_height": 0.1,
                 "aggregate_height": -0.5, "cleared_lines": 4 }, "version": 1 } )";
        const CpuConfig config = parse_cpu_config(shuffled);
        assert(config.version == 1);
        assert(config.weights.cleared_lines == 4.0);
        assert(config.weights.aggregate_height == -0.5);
        assert(config.weights.max_height == 0.1);
        assert(config.weights.holes == -5.5);
        assert(config.weights.covered_hole_cells == -2.0);
        assert(config.weights.bumpiness == 0.0);
        assert(
            serialize_cpu_config(config) ==
            R"({"version":1,"weights":{"cleared_lines":4.0,"aggregate_height":-0.5,"max_height":0.1,"holes":-5.5,"covered_hole_cells":-2.0,"bumpiness":0.0}})");
    }

    // 検証違反の拒否（各ケースは invalid_argument で拒否される）
    {
        // JSON不正・ルートがオブジェクトでない
        assert(is_rejected("{"));
        assert(is_rejected("[]"));
        assert(is_rejected("1"));
        // 末尾の余計な文字
        assert(is_rejected(std::string(kDefaultJson) + " x"));
        // 未知のトップキー・必須キーの欠落
        assert(is_rejected(
            R"({"version":1,"weights":{"cleared_lines":3.0,"aggregate_height":-0.35,"max_height":-0.45,"holes":-7.0,"covered_hole_cells":-1.25,"bumpiness":-0.25},"extra":1})"));
        assert(is_rejected(
            R"({"weights":{"cleared_lines":3.0,"aggregate_height":-0.35,"max_height":-0.45,"holes":-7.0,"covered_hole_cells":-1.25,"bumpiness":-0.25}})"));
        assert(is_rejected(R"({"version":1})"));
        // version が 1 以外、真偽値、非整数
        assert(is_rejected(
            R"({"version":2,"weights":{"cleared_lines":3.0,"aggregate_height":-0.35,"max_height":-0.45,"holes":-7.0,"covered_hole_cells":-1.25,"bumpiness":-0.25}})"));
        assert(is_rejected(
            R"({"version":true,"weights":{"cleared_lines":3.0,"aggregate_height":-0.35,"max_height":-0.45,"holes":-7.0,"covered_hole_cells":-1.25,"bumpiness":-0.25}})"));
        assert(is_rejected(
            R"({"version":1.0,"weights":{"cleared_lines":3.0,"aggregate_height":-0.35,"max_height":-0.45,"holes":-7.0,"covered_hole_cells":-1.25,"bumpiness":-0.25}})"));
        // weights がオブジェクトでない
        assert(is_rejected(R"({"version":1,"weights":[3.0,-0.35,-0.45,-7.0,-1.25,-0.25]})"));
        // weights のキーが5つ（欠落）・7つ（余分）・未知キーを含む
        assert(is_rejected(
            R"({"version":1,"weights":{"cleared_lines":3.0,"aggregate_height":-0.35,"max_height":-0.45,"holes":-7.0,"covered_hole_cells":-1.25}})"));
        assert(is_rejected(
            R"({"version":1,"weights":{"cleared_lines":3.0,"aggregate_height":-0.35,"max_height":-0.45,"holes":-7.0,"covered_hole_cells":-1.25,"bumpiness":-0.25,"extra":0}})"));
        assert(is_rejected(
            R"({"version":1,"weights":{"cleared_lines":3.0,"aggregate_height":-0.35,"max_height":-0.45,"holes":-7.0,"covered_hole_cells":-1.25,"unknown":-0.25}})"));
        // 重みが数値でない（真偽値・文字列・null）
        assert(is_rejected(
            R"({"version":1,"weights":{"cleared_lines":true,"aggregate_height":-0.35,"max_height":-0.45,"holes":-7.0,"covered_hole_cells":-1.25,"bumpiness":-0.25}})"));
        assert(is_rejected(
            R"({"version":1,"weights":{"cleared_lines":3.0,"aggregate_height":"-0.35","max_height":-0.45,"holes":-7.0,"covered_hole_cells":-1.25,"bumpiness":-0.25}})"));
        assert(is_rejected(
            R"({"version":1,"weights":{"cleared_lines":3.0,"aggregate_height":-0.35,"max_height":null,"holes":-7.0,"covered_hole_cells":-1.25,"bumpiness":-0.25}})"));
        // 重みが倍精度の範囲外（1e999）で、数値として読めない
        assert(is_rejected(
            R"({"version":1,"weights":{"cleared_lines":3.0,"aggregate_height":-0.35,"max_height":-0.45,"holes":1e999,"covered_hole_cells":-1.25,"bumpiness":-0.25}})"));
    }

    return 0;
}
