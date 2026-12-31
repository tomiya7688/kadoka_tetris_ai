#include <cassert>
#include <cmath>
#include <cstddef>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

#include "kadoka/tetris/runtime/benchmark_report.hpp"

namespace {

using kadoka::tetris::runtime::benchmark_report_to_json;
using kadoka::tetris::runtime::BenchmarkSingleReport;
using kadoka::tetris::runtime::GameReport;

/*
{
  "責務": { "make_sample_report": "テスト用に全キーへ値を入れた単独ベンチマーク結果を作る" },
  "処理": ["1ゲームを含む結果を作る", "文字列には JSON の特殊文字を含めない"],
  "引数": {},
  "戻り値": { "report": "テスト用の結果" }
}
*/
BenchmarkSingleReport make_sample_report() {
    BenchmarkSingleReport report;
    report.level = "easy";
    report.game_count = 1;
    report.max_pieces = 2;
    report.profile.implementation_id = "standard-visible-v5";
    report.profile.name = "easy";
    report.profile.search_depth = 1;
    report.profile.action_interval_ticks = 6;
    report.profile.lookahead_discount = 0.35;
    report.evaluator.evaluator_id = "visible-board-v1";
    report.evaluator.weights.holes = -7.0;
    report.summary.total_placements = 2;
    report.summary.average_placements = 2.0;
    GameReport game;
    game.level = "easy";
    game.seed = 50;
    game.placements = 2;
    game.game_over = false;
    report.games.push_back(game);
    return report;
}

/*
{
  "責務": { "find_or_fail": "JSON 文字列の中で部分文字列の位置を求める" },
  "処理": ["見つからなければテストを失敗させる"],
  "引数": {
    "json": "検索対象の JSON 文字列",
    "needle": "探す部分文字列"
  },
  "戻り値": { "position": "見つかった先頭位置" }
}
*/
std::size_t find_or_fail(const std::string& json, const std::string& needle) {
    const std::size_t position = json.find(needle);
    assert(position != std::string::npos);
    return position;
}

/*
{
  "責務": { "object_keys": "JSON 文字列の中で、指定位置の開き括弧から始まる入れ子のないオブジェクトのキー名を出現順に集める" },
  "処理": [
    "開き括弧の次から最初の閉じ括弧までを走査する",
    "引用符で囲まれ、直後がコロンの文字列をキーとして集める",
    "直後がコロンでない文字列（値）は除外する"
  ],
  "引数": {
    "json": "検索対象の JSON 文字列",
    "open_brace": "オブジェクトの開き括弧の位置"
  },
  "戻り値": { "keys": "キー名の一覧（出現順）" }
}
*/
std::vector<std::string> object_keys(const std::string& json, std::size_t open_brace) {
    std::vector<std::string> keys;
    std::size_t i = open_brace + 1;
    while (i < json.size() && json[i] != '}') {
        if (json[i] == '"') {
            // キー名は本テストの対象にエスケープを含まないので、次の引用符までを読む
            const std::size_t close = json.find('"', i + 1);
            assert(close != std::string::npos);
            if (close + 1 < json.size() && json[close + 1] == ':') {
                keys.push_back(json.substr(i + 1, close - i - 1));
            }
            i = close + 1;
        } else {
            ++i;
        }
    }
    return keys;
}

// schema_version が 4 で、単独の形式の値が出力されることを確認する
void test_schema_version_is_four() {
    // 既定値の schema_version が 4 であること
    const BenchmarkSingleReport report = make_sample_report();
    assert(report.benchmark_schema_version == 4);
    const std::string json = benchmark_report_to_json(report);
    assert(json.find("\"benchmark_schema_version\":4,") != std::string::npos);
    assert(json.find("\"mode\":\"single-level\"") != std::string::npos);
}

// 未計測の項目（攻撃量、T-Spin、判断時間など）が出力に含まれないことを確認する
void test_omits_unmeasured_keys() {
    // 0 固定だった項目のキーが、どのオブジェクトにも現れないこと
    const std::string json = benchmark_report_to_json(make_sample_report());
    const char* const omitted[] = {
        "\"total_attack_generated\":",
        "\"total_t_spins\":",
        "\"total_perfect_clears\":",
        "\"total_back_to_back_clears\":",
        "\"max_combo\":",
        "\"attack_per_placement\":",
        "\"attack_per_line\":",
        "\"average_ticks_per_placement\":",
        "\"decision_ms_per_placement\":",
        "\"average_peak_stack_height\":",
        "\"attack_generated\":",
        "\"t_spins\":",
        "\"perfect_clears\":",
        "\"back_to_back_clears\":",
        "\"ticks\":",
        "\"tick_limit_reached\":",
        "\"peak_stack_height\":",
        "\"average_stack_height\":",
        "\"decision_calls\":",
        "\"decision_seconds\":",
        "\"ticks_per_placement\":",
    };
    for (const char* const key : omitted) {
        assert(json.find(key) == std::string::npos);
    }
    // 計測している項目は残ること
    assert(json.find("\"lines_per_placement\":") != std::string::npos);
    assert(json.find("\"final_bumpiness\":") != std::string::npos);
}

// 最上位キーが設計書の順に並ぶことを確認する
void test_top_level_key_order() {
    // キーの出現位置が単調増加であること
    const std::string json = benchmark_report_to_json(make_sample_report());
    const std::size_t p1 = find_or_fail(json, "\"benchmark_schema_version\":");
    const std::size_t p2 = find_or_fail(json, "\"mode\":");
    const std::size_t p3 = find_or_fail(json, "\"level\":");
    const std::size_t p4 = find_or_fail(json, "\"game_count\":");
    const std::size_t p5 = find_or_fail(json, "\"max_pieces\":");
    const std::size_t p6 = find_or_fail(json, "\"profile\":");
    const std::size_t p7 = find_or_fail(json, "\"evaluator\":");
    const std::size_t p8 = find_or_fail(json, "\"summary\":");
    const std::size_t p9 = find_or_fail(json, "\"games\":");
    assert(p1 < p2 && p2 < p3 && p3 < p4 && p4 < p5);
    assert(p5 < p6 && p6 < p7 && p7 < p8 && p8 < p9);
    // 出力は同じ入力に対して同じ文字列になること
    assert(json == benchmark_report_to_json(make_sample_report()));
}

// 評価重みと game のキー順を確認する
void test_nested_key_order() {
    // weights は設計書の6項目順で出ること
    const std::string json = benchmark_report_to_json(make_sample_report());
    const std::size_t w1 = find_or_fail(json, "\"cleared_lines\":");
    const std::size_t w2 = find_or_fail(json, "\"aggregate_height\":");
    const std::size_t w3 = find_or_fail(json, "\"max_height\":");
    const std::size_t w4 = find_or_fail(json, "\"holes\":-7.0");
    const std::size_t w5 = find_or_fail(json, "\"covered_hole_cells\":");
    const std::size_t w6 = find_or_fail(json, "\"bumpiness\":");
    assert(w1 < w2 && w2 < w3 && w3 < w4 && w4 < w5 && w5 < w6);
    // game は level から始まり、final_bumpiness で終わること
    const std::size_t g1 = find_or_fail(json, "\"games\":[{\"level\":\"easy\",\"seed\":50,");
    const std::size_t g2 = find_or_fail(json, "\"final_bumpiness\":0}]}");
    assert(g1 < g2);
}

// profile、summary、games の要素のキーが設計書 schema 4 のキー順と一致することを確認する
void test_profile_summary_game_keys_match_schema4() {
    // 各オブジェクトのキー一覧が設計書の順と完全に一致すること（未計測キーの混入も検出する）
    const std::string json = benchmark_report_to_json(make_sample_report());

    const std::string profile_key = "\"profile\":";
    const std::size_t profile_open = find_or_fail(json, profile_key) + profile_key.size();
    assert(json[profile_open] == '{');
    const std::vector<std::string> profile_expected = {"implementation_id", "name", "search_depth",
                                                       "action_interval_ticks", "lookahead_discount"};
    assert(object_keys(json, profile_open) == profile_expected);

    const std::string summary_key = "\"summary\":";
    const std::size_t summary_open = find_or_fail(json, summary_key) + summary_key.size();
    assert(json[summary_open] == '{');
    const std::vector<std::string> summary_expected = {"total_placements",   "total_lines",   "game_overs",
                                                       "average_placements", "average_lines", "lines_per_placement"};
    assert(object_keys(json, summary_open) == summary_expected);

    const std::string games_key = "\"games\":[";
    const std::size_t game_open = find_or_fail(json, games_key) + games_key.size();
    assert(json[game_open] == '{');
    const std::vector<std::string> game_expected = {"level",
                                                    "seed",
                                                    "placements",
                                                    "lines",
                                                    "lines_per_placement",
                                                    "game_over",
                                                    "reached_piece_limit",
                                                    "final_stack_height",
                                                    "final_holes",
                                                    "final_bumpiness"};
    assert(object_keys(json, game_open) == game_expected);
}

// 文字列の値が JSON の規則どおりにエスケープされることを確認する
void test_string_escape() {
    // 二重引用符・バックスラッシュ・制御文字を変換する
    BenchmarkSingleReport report = make_sample_report();
    report.level = std::string("a\"b\\c\nd\te\x01", 10);
    const std::string json = benchmark_report_to_json(report);
    assert(json.find("\"level\":\"a\\\"b\\\\c\\nd\\te\\u0001\"") != std::string::npos);
}

// NaN と無限大が std::invalid_argument になることを確認する
void test_non_finite_real_throws() {
    // トップ直下の小数（summary 内）で NaN を拒否すること
    BenchmarkSingleReport nan_report = make_sample_report();
    nan_report.summary.average_placements = std::numeric_limits<double>::quiet_NaN();
    bool thrown = false;
    try {
        (void)benchmark_report_to_json(nan_report);
    } catch (const std::invalid_argument&) {
        thrown = true;
    }
    assert(thrown);

    // games 内の無限大も拒否すること
    BenchmarkSingleReport inf_report = make_sample_report();
    inf_report.games[0].lines_per_placement = std::numeric_limits<double>::infinity();
    thrown = false;
    try {
        (void)benchmark_report_to_json(inf_report);
    } catch (const std::invalid_argument&) {
        thrown = true;
    }
    assert(thrown);
}

} // namespace

int main() {
    test_schema_version_is_four();
    test_omits_unmeasured_keys();
    test_top_level_key_order();
    test_nested_key_order();
    test_profile_summary_game_keys_match_schema4();
    test_string_escape();
    test_non_finite_real_throws();
    return 0;
}
