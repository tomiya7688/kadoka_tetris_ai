#include "kadoka/tetris/board_evaluator.hpp"
#include "kadoka/tetris/search_profile.hpp"
#include "kadoka/tetris/runtime/benchmark_report.hpp"
#include "kadoka/tetris/runtime/benchmark_runner.hpp"

#include <array>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace {

using kadoka::tetris::BoardWeights;
using kadoka::tetris::CpuStrength;
using kadoka::tetris::runtime::BenchmarkGameResult;
using kadoka::tetris::runtime::BenchmarkSingleReport;
using kadoka::tetris::runtime::EvaluatorReport;
using kadoka::tetris::runtime::GameReport;
using kadoka::tetris::runtime::ProfileReport;
using kadoka::tetris::runtime::SummaryReport;

/*
{
  "責務": { "CompareOptions": "コマンドラインから受け取った比較の実行条件を保持する" },
  "フィールド": {
    "games": "各強さで実行するゲーム数（1以上、既定は 1）",
    "seed": "先頭ゲームの seed。ゲームごとに seed + i を使い、強さの間で同じ値を共有する（既定は 0）",
    "max_pieces": "1ゲームの配置数上限（1以上、既定は 100）",
    "show_help": "--help または -h が指定されたら真。真の時は他の値を使わず使い方を出す"
  },
  "副作用": { "なし": "値を保持するだけで外部状態を変更しない" },
  "補足": ["強さは easy、normal、hard の3段階を固定で比較する"]
}
*/
struct CompareOptions {
    int games = 1;
    std::uint64_t seed = 0;
    int max_pieces = 100;
    bool show_help = false;
};

/*
{
  "責務": { "usage_text": "使い方の文字列を返す" },
  "処理": ["オプション名と既定値を1つの文字列にまとめる"],
  "引数": {},
  "戻り値": { "text": "使い方の文字列（末尾に改行を含む）" },
  "副作用": "なし",
  "エラー": "なし",
  "補足": ["不正な引数の時に標準エラーへ出す"]
}
*/
std::string usage_text() {
    return "使い方: kadoka_tetris_strength_compare [--games N] [--seed S] [--max-pieces M]\n"
           "  --games     各強さのゲーム数、1以上（既定 1）\n"
           "  --seed      先頭ゲームの seed。ゲームごとに seed + i を使う（既定 0）\n"
           "  --max-pieces 1ゲームの配置数上限、1以上（既定 100）\n"
           "  easy、normal、hard の3段階を同じ seed 範囲で比較し、JSON を1行出す\n";
}

/*
{
  "責務": { "strength_name": "CpuStrength の名前を、出力に使う難易度名へ対応付ける" },
  "処理": ["Easy は easy、Normal は normal、Hard は hard を返す", "定義外の値は例外にする"],
  "引数": { "strength": "CPUの強さ" },
  "戻り値": { "name": "難易度名" },
  "副作用": "なし",
  "エラー": { "std::invalid_argument": "定義外の列挙値が渡された場合" },
  "補足": ["難易度名は JSON のキーと level に使う"]
}
*/
std::string strength_name(CpuStrength strength) {
    switch (strength) {
    case CpuStrength::Easy:
        return "easy";
    case CpuStrength::Normal:
        return "normal";
    case CpuStrength::Hard:
        return "hard";
    }
    throw std::invalid_argument("未知の強さが指定されました");
}

/*
{
  "責務": { "parse_positive_int": "1以上の10進整数を文字列から読む" },
  "処理": ["文字列全体を整数として読めた場合だけ値を返す", "1未満や int の範囲外、余分な文字を含む場合は例外にする"],
  "引数": { "text": "読む文字列", "option": "エラーメッセージに出すオプション名" },
  "戻り値": { "value": "読んだ整数（1以上）" },
  "副作用": "なし",
  "エラー": { "std::invalid_argument": "整数として読めない、または1未満の場合" },
  "補足": ["数字の前の符号は受け付けない"]
}
*/
int parse_positive_int(std::string_view text, std::string_view option) {
    int value = 0;
    const char* first = text.data();
    const char* last = text.data() + text.size();
    const auto result = std::from_chars(first, last, value);
    if (result.ec != std::errc{} || result.ptr != last || text.empty()) {
        throw std::invalid_argument(std::string(option) + " は整数で指定してください");
    }
    if (value < 1) {
        throw std::invalid_argument(std::string(option) + " は1以上で指定してください");
    }
    return value;
}

/*
{
  "責務": { "parse_seed": "符号なしの10進整数を seed として文字列から読む" },
  "処理": ["文字列全体を uint64_t として読めた場合だけ値を返す", "負の値や範囲外、余分な文字を含む場合は例外にする"],
  "引数": { "text": "読む文字列" },
  "戻り値": { "seed": "読んだ seed" },
  "副作用": "なし",
  "エラー": { "std::invalid_argument": "整数として読めない場合" },
  "補足": ["0 も有効な seed とする"]
}
*/
std::uint64_t parse_seed(std::string_view text) {
    std::uint64_t value = 0;
    const char* first = text.data();
    const char* last = text.data() + text.size();
    const auto result = std::from_chars(first, last, value);
    if (result.ec != std::errc{} || result.ptr != last || text.empty()) {
        throw std::invalid_argument("--seed は0以上の整数で指定してください");
    }
    return value;
}

/*
{
  "責務": { "parse_args": "コマンドライン引数を CompareOptions へ読み取る" },
  "処理": [
    "--key value と --key=value の両方を受け付ける",
    "--help または -h が出た時点で show_help を真にして、残りの引数は読まずに返す",
    "既知のオプション（--games、--seed、--max-pieces）以外は例外にする",
    "値が無いオプションは例外にする",
    "各値を対応する型へ変換し、範囲外なら例外にする"
  ],
  "引数": { "argc": "引数の個数", "argv": "引数の配列" },
  "戻り値": { "options": "読み取った実行条件（show_help が真なら他の値は既定のまま）" },
  "副作用": "なし",
  "エラー": { "std::invalid_argument": "不正な引数、未知のオプション、値の欠落、範囲外の値の場合" },
  "補足": ["--help は位置を問わず有効にする", "--help より前の不正な引数はエラーになる"]
}
*/
CompareOptions parse_args(int argc, char** argv) {
    CompareOptions options;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg == "--help" || arg == "-h") {
            options.show_help = true;
            return options;
        }
        if (arg.substr(0, 2) != "--") {
            throw std::invalid_argument("不明な引数です: " + std::string(arg));
        }

        // "--key=value" の形式なら = で分け、そうでなければ次の引数を値とする
        std::string_view key = arg;
        std::string_view value;
        bool has_value = false;
        const auto eq = arg.find('=');
        if (eq != std::string_view::npos) {
            key = arg.substr(0, eq);
            value = arg.substr(eq + 1);
            has_value = true;
        }
        if (!has_value) {
            if (i + 1 >= argc) {
                throw std::invalid_argument(std::string(key) + " の値がありません");
            }
            value = argv[++i];
        }

        if (key == "--games") {
            options.games = parse_positive_int(value, "--games");
        } else if (key == "--seed") {
            options.seed = parse_seed(value);
        } else if (key == "--max-pieces") {
            options.max_pieces = parse_positive_int(value, "--max-pieces");
        } else {
            throw std::invalid_argument("不明なオプションです: " + std::string(key));
        }
    }
    return options;
}

/*
{
  "責務": { "build_summary": "1つの強さの全ゲームの結果から summary を集計する" },
  "処理": [
    "総配置数と総消去行数を、各ゲームの値の合計にする",
    "ゲームオーバー数は game_over が真のゲームの数にする",
    "1ゲームあたりの平均は合計をゲーム数で割る",
    "配置あたりの消去行数は総消去行数を総配置数で割る（配置が0の時は0）"
  ],
  "引数": { "results": "各ゲームの結果（1件以上）" },
  "戻り値": { "summary": "集計値（SummaryReport）" },
  "副作用": "なし",
  "エラー": "なし",
  "補足": ["未計測の項目は BenchmarkGameResult に無いため出力しない"]
}
*/
SummaryReport build_summary(const std::vector<BenchmarkGameResult>& results) {
    SummaryReport summary;
    std::int64_t total_placements = 0;
    std::int64_t total_lines = 0;
    std::int64_t game_overs = 0;
    for (const auto& r : results) {
        total_placements += r.placements;
        total_lines += r.lines;
        if (r.game_over) {
            ++game_overs;
        }
    }

    const auto games = static_cast<double>(results.size());
    summary.total_placements = total_placements;
    summary.total_lines = total_lines;
    summary.game_overs = game_overs;
    summary.average_placements = static_cast<double>(total_placements) / games;
    summary.average_lines = static_cast<double>(total_lines) / games;
    if (total_placements > 0) {
        summary.lines_per_placement = static_cast<double>(total_lines) / static_cast<double>(total_placements);
    }
    return summary;
}

/*
{
  "責務": { "build_game_report": "1ゲームの結果を GameReport へ写す" },
  "処理": [
    "配置数、消去行数、ゲームオーバー、上限到達、終了時の盤面指標を写す",
    "配置あたりの消去行数は配置が0の時は0とする"
  ],
  "引数": { "level": "難易度名", "seed": "このゲームの seed", "result": "ゲームの結果" },
  "戻り値": { "game": "1ゲーム分の出力（GameReport）" },
  "副作用": "なし",
  "エラー": "なし",
  "補足": ["終了時の盤面指標は、可視盤面の最大列高・穴数・凹凸を指す"]
}
*/
GameReport build_game_report(const std::string& level, std::uint64_t seed, const BenchmarkGameResult& result) {
    GameReport game;
    game.level = level;
    game.seed = static_cast<std::int64_t>(seed);
    game.placements = result.placements;
    game.lines = result.lines;
    if (result.placements > 0) {
        game.lines_per_placement = static_cast<double>(result.lines) / static_cast<double>(result.placements);
    }
    game.game_over = result.game_over;
    game.reached_piece_limit = result.reached_piece_limit;
    game.final_stack_height = result.final_metrics.stack_height;
    game.final_holes = result.final_metrics.holes;
    game.final_bumpiness = result.final_metrics.bumpiness;
    return game;
}

/*
{
  "責務": { "build_level_report": "1つの強さの結果から単独ベンチマークの BenchmarkSingleReport を組み立てる" },
  "処理": [
    "mode は single-level、benchmark_schema_version は 4 とする",
    "profile は強さに対応する探索プロファイルから作り、implementation_id は standard-visible-v5 とする",
    "evaluator は既定の評価重み（BoardWeights の既定値）から作り、evaluator_id は visible-board-v1 とする",
    "games は seed + i の順に、各ゲームの結果を並べる",
    "summary は build_summary で集計する"
  ],
  "引数": {
    "options": "比較の実行条件（seed、max_pieces、games を使う）",
    "strength": "この報告の CPU の強さ",
    "results": "この強さの各ゲームの結果（options.games 件）"
  },
  "戻り値": { "report": "出力する単独ベンチマークの結果" },
  "副作用": "なし",
  "エラー": { "std::invalid_argument": "強さが定義外の場合" },
  "補足": ["run_benchmark_game は既定の BoardWeights を使うため、evaluator.weights も既定値を出す"]
}
*/
BenchmarkSingleReport build_level_report(const CompareOptions& options, CpuStrength strength,
                                         const std::vector<BenchmarkGameResult>& results) {
    BenchmarkSingleReport report;
    const std::string level = strength_name(strength);
    const auto profile = kadoka::tetris::search_profile_for(strength);

    report.benchmark_schema_version = 4;
    report.mode = "single-level";
    report.level = level;
    report.game_count = options.games;
    report.max_pieces = options.max_pieces;

    ProfileReport profile_report;
    profile_report.implementation_id = "standard-visible-v5";
    profile_report.name = level;
    profile_report.search_depth = profile.search_depth;
    profile_report.action_interval_ticks = profile.action_interval_ticks;
    profile_report.lookahead_discount = profile.lookahead_discount;
    report.profile = profile_report;

    // 既定の評価重みを出力する（run_benchmark_game は既定の BoardWeights を使う）
    const BoardWeights weights{};
    EvaluatorReport evaluator;
    evaluator.evaluator_id = "visible-board-v1";
    evaluator.weights.cleared_lines = weights.cleared_lines;
    evaluator.weights.aggregate_height = weights.aggregate_height;
    evaluator.weights.max_height = weights.max_height;
    evaluator.weights.holes = weights.holes;
    evaluator.weights.covered_hole_cells = weights.covered_hole_cells;
    evaluator.weights.bumpiness = weights.bumpiness;
    report.evaluator = evaluator;

    report.summary = build_summary(results);

    report.games.reserve(results.size());
    for (std::size_t i = 0; i < results.size(); ++i) {
        const std::uint64_t seed = options.seed + static_cast<std::uint64_t>(i);
        report.games.push_back(build_game_report(level, seed, results[i]));
    }
    return report;
}

/*
{
  "責務": { "real_to_json": "有限の小数を、最短の往復表現の JSON 数値にする" },
  "処理": [
    "std::to_chars で最短の往復表現を作る",
    "整数に見える値（. も e も無い）の末尾に .0 を付ける"
  ],
  "引数": { "value": "出力する小数" },
  "戻り値": { "json": "JSON の数値の文字列" },
  "副作用": "なし",
  "エラー": { "std::invalid_argument": "NaN または無限大の場合" },
  "補足": ["単独ベンチマークの出力（benchmark_report_to_json）と同じ書式に合わせる"]
}
*/
std::string real_to_json(double value) {
    if (!std::isfinite(value)) {
        throw std::invalid_argument("JSON に書けない小数が指定されました");
    }
    std::array<char, 64> buffer{};
    const auto result = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value);
    if (result.ec != std::errc{}) {
        throw std::invalid_argument("小数の変換に失敗しました");
    }
    std::string text(buffer.data(), result.ptr);
    if (text.find_first_of(".eE") == std::string::npos) {
        text += ".0";
    }
    return text;
}

/*
{
  "責務": { "summary_to_json": "集計値を summary の JSON オブジェクトにする" },
  "処理": ["キーの順は total_placements、total_lines、game_overs、average_placements、average_lines、lines_per_placement とする"],
  "引数": { "summary": "集計値（SummaryReport）" },
  "戻り値": { "json": "summary の JSON オブジェクト（1行）" },
  "副作用": "なし",
  "エラー": { "std::invalid_argument": "小数に NaN または無限大が含まれる場合" },
  "補足": ["文字列を含まないため、エスケープは行わない"]
}
*/
std::string summary_to_json(const SummaryReport& summary) {
    std::string json = "{";
    json += "\"total_placements\":" + std::to_string(summary.total_placements) + ",";
    json += "\"total_lines\":" + std::to_string(summary.total_lines) + ",";
    json += "\"game_overs\":" + std::to_string(summary.game_overs) + ",";
    json += "\"average_placements\":" + real_to_json(summary.average_placements) + ",";
    json += "\"average_lines\":" + real_to_json(summary.average_lines) + ",";
    json += "\"lines_per_placement\":" + real_to_json(summary.lines_per_placement);
    json += "}";
    return json;
}

/*
{
  "責務": { "evaluator_to_json": "評価器の識別子と重みを evaluator の JSON オブジェクトにする" },
  "処理": [
    "evaluator_id を文字列として書く（JSON の特殊文字を含まない前提）",
    "weights は cleared_lines、aggregate_height、max_height、holes、covered_hole_cells、bumpiness の順に書く"
  ],
  "引数": { "evaluator": "評価器（EvaluatorReport）" },
  "戻り値": { "json": "evaluator の JSON オブジェクト（1行）" },
  "副作用": "なし",
  "エラー": { "std::invalid_argument": "重みに NaN または無限大が含まれる場合" },
  "補足": ["比較の出力で、全強さ共通の評価器を1回だけ出すために使う"]
}
*/
std::string evaluator_to_json(const EvaluatorReport& evaluator) {
    const auto& w = evaluator.weights;
    std::string json = "{";
    json += "\"evaluator_id\":\"" + evaluator.evaluator_id + "\",";
    json += "\"weights\":{";
    json += "\"cleared_lines\":" + real_to_json(w.cleared_lines) + ",";
    json += "\"aggregate_height\":" + real_to_json(w.aggregate_height) + ",";
    json += "\"max_height\":" + real_to_json(w.max_height) + ",";
    json += "\"holes\":" + real_to_json(w.holes) + ",";
    json += "\"covered_hole_cells\":" + real_to_json(w.covered_hole_cells) + ",";
    json += "\"bumpiness\":" + real_to_json(w.bumpiness);
    json += "}}";
    return json;
}

/*
{
  "責務": { "compare_report_to_json": "強さごとの結果を、版付きの1行の比較 JSON 文字列へ変換する" },
  "処理": [
    "benchmark_schema_version は 4、mode は comparison とする",
    "seed_start、game_count、max_pieces は実行条件の値を書く",
    "evaluator は先頭の強さの評価器を書く（全強さで共通のため）",
    "summary_by_level は強さの名前をキーに summary を並べる",
    "levels は強さの名前をキーに benchmark_report_to_json の結果をそのまま並べる"
  ],
  "引数": {
    "options": "比較の実行条件",
    "reports": "強さごとの単独ベンチマーク結果（easy、normal、hard の順）"
  },
  "戻り値": { "json": "改行を含まない JSON の1行（末尾の改行は含まない）" },
  "副作用": "なし",
  "エラー": { "std::invalid_argument": "小数に NaN または無限大が含まれる場合" },
  "補足": ["reports が空の時は evaluator を null にする"]
}
*/
std::string compare_report_to_json(const CompareOptions& options, const std::vector<BenchmarkSingleReport>& reports) {
    std::string evaluator = "null";
    if (!reports.empty()) {
        evaluator = evaluator_to_json(reports.front().evaluator);
    }

    std::string summary_by_level = "{";
    std::string levels = "{";
    for (std::size_t i = 0; i < reports.size(); ++i) {
        const std::string sep = (i == 0) ? "" : ",";
        summary_by_level += sep + "\"" + reports[i].level + "\":" + summary_to_json(reports[i].summary);
        levels += sep + "\"" + reports[i].level + "\":" + kadoka::tetris::runtime::benchmark_report_to_json(reports[i]);
    }
    summary_by_level += "}";
    levels += "}";

    std::string json = "{";
    json += "\"benchmark_schema_version\":4,";
    json += "\"mode\":\"comparison\",";
    json += "\"seed_start\":" + std::to_string(options.seed) + ",";
    json += "\"game_count\":" + std::to_string(options.games) + ",";
    json += "\"max_pieces\":" + std::to_string(options.max_pieces) + ",";
    json += "\"evaluator\":" + evaluator + ",";
    json += "\"summary_by_level\":" + summary_by_level + ",";
    json += "\"levels\":" + levels;
    json += "}";
    return json;
}

/*
{
  "責務": { "run_compare_cli": "easy、normal、hard を同じ seed 範囲で実行し、比較 JSON を1行出す" },
  "処理": [
    "強さごとに、seed + i を使って run_benchmark_game を games 回実行する",
    "各強さの結果を build_level_report で単独の報告にまとめる",
    "compare_report_to_json で1行の JSON にして標準出力へ出す"
  ],
  "引数": { "options": "検査済みの実行条件" },
  "戻り値": { "exit_code": "成功なら0、実行時の例外なら1" },
  "副作用": { "標準出力": "JSON を1行出す", "標準エラー": "実行時の例外のメッセージを出す" },
  "エラー": { "終了コード1": "実行時に例外が発生した場合" },
  "補足": ["同じ引数には同じ出力を返す"]
}
*/
int run_compare_cli(const CompareOptions& options) {
    try {
        const std::array<CpuStrength, 3> strengths{CpuStrength::Easy, CpuStrength::Normal, CpuStrength::Hard};
        std::vector<BenchmarkSingleReport> reports;
        reports.reserve(strengths.size());
        for (const CpuStrength strength : strengths) {
            std::vector<BenchmarkGameResult> results;
            results.reserve(static_cast<std::size_t>(options.games));
            for (int i = 0; i < options.games; ++i) {
                const std::uint64_t seed = options.seed + static_cast<std::uint64_t>(i);
                results.push_back(kadoka::tetris::runtime::run_benchmark_game(seed, strength, options.max_pieces));
            }
            reports.push_back(build_level_report(options, strength, results));
        }
        std::cout << compare_report_to_json(options, reports) << '\n';
    } catch (const std::exception& e) {
        std::cerr << "強さの比較の実行に失敗しました: " << e.what() << '\n';
        return 1;
    }
    return 0;
}

} // namespace

/*
{
  "責務": { "main": "CPU の強さ比較の CLI を実行し、結果を JSON の1行として標準出力へ出す" },
  "処理": [
    "引数を読み、不正なら使い方を標準エラーに出して終了コード2を返す",
    "--help または -h は使い方を標準出力に出して終了コード0を返す",
    "run_compare_cli で easy、normal、hard を比較して返す"
  ],
  "引数": { "argc": "引数の個数", "argv": "引数の配列（--games、--seed、--max-pieces）" },
  "戻り値": { "exit_code": "成功なら0、不正な引数なら2、実行時の例外なら1" },
  "副作用": { "標準出力": "JSON を1行出す", "標準エラー": "不正な引数や実行時の例外のメッセージを出す" },
  "エラー": { "終了コード2": "不正な引数の場合", "終了コード1": "実行時に例外が発生した場合" },
  "補足": ["同じ引数には同じ出力を返す"]
}
*/
int main(int argc, char** argv) {
    CompareOptions options;
    try {
        options = parse_args(argc, argv);
    } catch (const std::invalid_argument& e) {
        std::cerr << e.what() << '\n' << usage_text();
        return 2;
    }

    if (options.show_help) {
        std::cout << usage_text();
        return 0;
    }

    return run_compare_cli(options);
}
