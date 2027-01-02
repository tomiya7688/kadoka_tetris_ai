#include "kadoka/tetris/board_evaluator.hpp"
#include "kadoka/tetris/search_profile.hpp"
#include "kadoka/tetris/runtime/benchmark_report.hpp"
#include "kadoka/tetris/runtime/benchmark_runner.hpp"
#include "kadoka/tetris/runtime/mirrored_versus.hpp"
#include "kadoka/tetris/runtime/versus_autoplay.hpp"

#include <charconv>
#include <cstdint>
#include <iostream>
#include <limits>
#include <optional>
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
  "責務": { "CliOptions": "コマンドラインから受け取った実行条件を保持する" },
  "フィールド": {
    "strength": "CPUの強さ（既定は easy）",
    "games": "ゲーム数（1以上、既定は 10）",
    "seed": "先頭ゲームの seed。ゲームごとに seed + i を使う（既定は 1）。対戦では対戦1局の seed",
    "max_pieces": "1ゲームの配置数上限（1以上、既定は 100）。対戦では両者の総ピース数の上限",
    "show_help": "--help または -h が指定されたら真。真の時は他の値を使わず使い方を出す",
    "versus": "--versus が指定されたら真。真の時は単独ベンチマークではなく2プレイヤー対戦1局を実行する",
    "games_given": "--games が指定されたら真。対戦では使えないため、指定の有無を検査する",
    "max_ticks": "対戦の経過 tick の上限（--max-ticks で指定、1以上）。未指定なら empty で無制限とする"
  },
  "補足": ["値型として扱い、副作用はない"]
}
*/
struct CliOptions {
    CpuStrength strength = CpuStrength::Easy;
    int games = 10;
    std::uint64_t seed = 1;
    int max_pieces = 100;
    bool show_help = false;
    bool versus = false;
    bool versus_mirrored = false; // --versus-mirrored が指定されたら真。座席反転の2局対戦を1行の JSON で出す
    bool games_given = false;
    std::optional<std::uint64_t> max_ticks{};
};

/*
{
  "責務": { "usage_text": "使い方の文字列を返す" },
  "処理": ["オプション名、既定値、強さの選択肢を1つの文字列にまとめる"],
  "引数": {},
  "戻り値": { "text": "使い方の文字列（末尾に改行を含む）" },
  "副作用": "なし",
  "エラー": "なし",
  "補足": ["不正な引数の時に標準エラーへ出す"]
}
*/
std::string usage_text() {
    return "使い方: kadoka_tetris_benchmark [--strength easy|normal|hard] [--games N] [--seed S] [--max-pieces M] "
           "[--versus] [--max-ticks T]\n"
           "  --strength  CPUの強さ（既定 easy）\n"
           "  --games     ゲーム数、1以上（既定 10）\n"
           "  --seed      先頭ゲームの seed。ゲームごとに seed + i を使う（既定 1）\n"
           "  --max-pieces 1ゲームの配置数上限、1以上（既定 100）\n"
           "  --versus    2プレイヤー対戦を1局実行する（--games は使えない）。JSON を1行出す\n"
           "  --max-ticks 対戦の経過 tick の上限、1以上（--versus で使う。省略時は無制限）\n";
}

/*
{
  "責務": { "parse_strength": "強さの名前を CpuStrength へ対応付ける" },
  "処理": ["easy・normal・hard の名前だけを受け付ける", "それ以外は例外にする"],
  "引数": { "name": "強さの名前" },
  "戻り値": { "strength": "対応する CpuStrength" },
  "副作用": "なし",
  "エラー": { "std::invalid_argument": "名前が easy・normal・hard のいずれでもない場合" },
  "補足": ["大文字小文字は区別する"]
}
*/
CpuStrength parse_strength(std::string_view name) {
    if (name == "easy") {
        return CpuStrength::Easy;
    }
    if (name == "normal") {
        return CpuStrength::Normal;
    }
    if (name == "hard") {
        return CpuStrength::Hard;
    }
    throw std::invalid_argument("--strength は easy、normal、hard のいずれかです");
}

/*
{
  "責務": { "strength_name": "CpuStrength の名前を、出力に使う難易度名へ対応付ける" },
  "処理": ["Easy は easy、Normal は normal、Hard は hard を返す", "定義外の値は hard と同じ扱いにしない（例外にする）"],
  "引数": { "strength": "CPUの強さ" },
  "戻り値": { "name": "難易度名" },
  "副作用": "なし",
  "エラー": { "std::invalid_argument": "定義外の列挙値が渡された場合" },
  "補足": ["難易度名は JSON の level と profile.name に使う"]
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
  "責務": { "parse_args": "コマンドライン引数を CliOptions へ読み取る" },
  "処理": [
    "--key value と --key=value の両方を受け付ける",
    "--help または -h が出た時点で show_help を真にして、残りの引数は読まずに返す",
    "--versus は値を取らない単独の指定として、値の読み取りより先に処理する",
    "--max-ticks は1以上の整数を読み、max_ticks に入れる（0 や不正な値は例外にする）",
    "既知のオプション（--strength、--games、--seed、--max-pieces、--versus、--max-ticks）以外は例外にする",
    "値が無いオプションは例外にする",
    "各値を対応する型へ変換し、範囲外なら例外にする",
    "--versus と --games の同時指定は例外にする"
  ],
  "引数": { "argc": "引数の個数", "argv": "引数の配列" },
  "戻り値": { "options": "読み取った実行条件（show_help が真なら他の値は既定のまま）" },
  "副作用": "なし",
  "エラー": { "std::invalid_argument": "不正な引数、未知のオプション、値の欠落、範囲外の値の場合" },
  "補足": ["--help は位置を問わず有効にする（例: --games 2 --help）", "--help より前の不正な引数はエラーになる"]
}
*/
CliOptions parse_args(int argc, char** argv) {
    CliOptions options;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg(argv[i]);
        if (arg == "--help" || arg == "-h") {
            options.show_help = true;
            return options;
        }
        if (arg.substr(0, 2) != "--") {
            throw std::invalid_argument("不明な引数です: " + std::string(arg));
        }

        // --versus は値を取らない単独の指定なので、値の読み取りより先に処理する
        if (arg == "--versus") {
            options.versus = true;
            continue;
        }

        // --versus-mirrored も値を取らない単独の指定なので、値の読み取りより先に処理する
        if (arg == "--versus-mirrored") {
            options.versus_mirrored = true;
            continue;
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
        if (key == "--versus") {
            throw std::invalid_argument("--versus は値を取りません");
        }
        if (key == "--versus-mirrored") {
            throw std::invalid_argument("--versus-mirrored は値を取りません");
        }
        if (!has_value) {
            if (i + 1 >= argc) {
                throw std::invalid_argument(std::string(key) + " の値がありません");
            }
            value = argv[++i];
        }

        if (key == "--strength") {
            options.strength = parse_strength(value);
        } else if (key == "--games") {
            options.games = parse_positive_int(value, "--games");
            options.games_given = true;
        } else if (key == "--seed") {
            options.seed = parse_seed(value);
        } else if (key == "--max-pieces") {
            options.max_pieces = parse_positive_int(value, "--max-pieces");
        } else if (key == "--max-ticks") {
            options.max_ticks = static_cast<std::uint64_t>(parse_positive_int(value, "--max-ticks"));
        } else {
            throw std::invalid_argument("不明なオプションです: " + std::string(key));
        }
    }
    if (options.versus && options.games_given) {
        throw std::invalid_argument("--versus と --games は同時に指定できません");
    }
    if (options.versus_mirrored && options.games_given) {
        throw std::invalid_argument("--versus-mirrored と --games は同時に指定できません");
    }
    if (options.versus && options.versus_mirrored) {
        throw std::invalid_argument("--versus と --versus-mirrored は同時に指定できません");
    }
    return options;
}

/*
{
  "責務": { "build_summary": "全ゲームの結果から単独ベンチマークの summary を集計する" },
  "処理": [
    "総配置数と総消去行数を、各ゲームの値の合計にする",
    "ゲームオーバー数は game_over が真のゲームの数にする",
    "1ゲームあたりの平均は合計をゲーム数で割る",
    "配置あたりの消去行数は総消去行数を総配置数で割る（配置が0の時は0）",
    "設計書に集計の定義が無い項目は既定値の0のままにする"
  ],
  "引数": { "results": "各ゲームの結果（1件以上）" },
  "戻り値": { "summary": "集計値（SummaryReport）" },
  "副作用": "なし",
  "エラー": "なし",
  "補足": [
    "攻撃量、T-Spin、パーフェクトクリア、B2B、最大コンボ、tick、判断時間、ピーク時の値は BenchmarkGameResult に無いため 0 のままにする",
    "平均と割合は小数で扱う"
  ]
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
    "配置あたりの消去行数は配置が0の時は0とする",
    "設計書に定義が無い項目（攻撃量、T-Spin など）は既定値の0のままにする"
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
  "責務": { "build_report": "全ゲームの結果から単独ベンチマークの BenchmarkSingleReport を組み立てる" },
  "処理": [
    "mode は single-level、benchmark_schema_version は 3 とする",
    "profile は強さに対応する探索プロファイルから作り、implementation_id は standard-visible-v5 とする",
    "evaluator は既定の評価重み（BoardWeights の既定値）から作り、evaluator_id は visible-board-v1 とする",
    "games は seed + i の順に、各ゲームの結果を並べる",
    "summary は build_summary で集計する"
  ],
  "引数": { "options": "実行条件", "results": "各ゲームの結果（options.games 件）" },
  "戻り値": { "report": "出力する単独ベンチマークの結果" },
  "副作用": "なし",
  "エラー": { "std::invalid_argument": "強さが定義外の場合" },
  "補足": ["run_benchmark_game は既定の BoardWeights を使うため、evaluator.weights も既定値を出す"]
}
*/
BenchmarkSingleReport build_report(const CliOptions& options, const std::vector<BenchmarkGameResult>& results) {
    BenchmarkSingleReport report;
    const std::string level = strength_name(options.strength);
    const auto profile = kadoka::tetris::search_profile_for(options.strength);

    report.benchmark_schema_version = 3;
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
  "責務": { "versus_report_to_json": "対戦1局の結果を、版付きの1行の JSON 文字列へ変換する" },
  "処理": [
    "versus_benchmark_schema_version は 1、mode は cpu-versus とする",
    "winner は勝者のプレイヤー番号、引き分けなら null にする",
    "outgoing_attack は添字がプレイヤー番号の配列にする",
    "max_ticks は指定があれば数、省略時は null にする",
    "キーの順は versus_benchmark_schema_version、mode、level、seed、max_pieces、winner、total_pieces、outgoing_attack、ticks_used、max_ticks とする"
  ],
  "引数": {
    "options": "実行条件（強さ、seed、max_pieces を使う）",
    "result": "対戦1局の結果（run_versus_autoplay の戻り値）"
  },
  "戻り値": { "json": "改行を含まない JSON の1行（末尾の改行は含まない）" },
  "副作用": "なし",
  "エラー": { "std::invalid_argument": "強さが定義外の場合（strength_name から伝播する）" },
  "補足": ["文字列には JSON の特殊文字を含まないため、エスケープは行わない"]
}
*/
std::string versus_report_to_json(const CliOptions& options,
                                  const kadoka::tetris::runtime::VersusAutoplayResult& result) {
    const std::string winner = result.winner ? std::to_string(*result.winner) : std::string("null");
    std::string json = "{";
    json += "\"versus_benchmark_schema_version\":1,";
    json += "\"mode\":\"cpu-versus\",";
    json += "\"level\":\"" + strength_name(options.strength) + "\",";
    json += "\"seed\":" + std::to_string(options.seed) + ",";
    json += "\"max_pieces\":" + std::to_string(options.max_pieces) + ",";
    json += "\"winner\":" + winner + ",";
    json += "\"total_pieces\":" + std::to_string(result.total_pieces) + ",";
    json += "\"outgoing_attack\":[" + std::to_string(result.outgoing_attack[0]) + "," +
            std::to_string(result.outgoing_attack[1]) + "],";
    json += "\"ticks_used\":" + std::to_string(result.ticks_used) + ",";
    const std::string max_ticks = options.max_ticks ? std::to_string(*options.max_ticks) : std::string("null");
    json += "\"max_ticks\":" + max_ticks;
    json += "}";
    return json;
}

/*
{
  "責務": { "run_versus_cli": "--versus の指定で、対戦1局を実行して JSON を1行出す" },
  "処理": [
    "run_versus_autoplay を seed、強さ、max_pieces、max_ticks（省略時は無制限）で1回実行する",
    "結果を versus_report_to_json で JSON にし、末尾に改行を付けて標準出力へ出す"
  ],
  "引数": { "options": "検査済みの実行条件（versus が真）" },
  "戻り値": { "exit_code": "成功なら0、実行時の例外なら1" },
  "副作用": { "標準出力": "JSON を1行出す", "標準エラー": "実行時の例外のメッセージを出す" },
  "エラー": { "終了コード1": "実行時に例外が発生した場合" },
  "補足": ["同じ引数には同じ出力を返す"]
}
*/
int run_versus_cli(const CliOptions& options) {
    try {
        // 上限が省略されたら、tick の上限を無制限（uint64 の最大値）にする
        const std::uint64_t max_ticks = options.max_ticks.value_or(std::numeric_limits<std::uint64_t>::max());
        const auto result = kadoka::tetris::runtime::run_versus_autoplay(options.seed, options.strength,
                                                                         options.max_pieces, max_ticks);
        std::cout << versus_report_to_json(options, result) << '\n';
    } catch (const std::exception& e) {
        std::cerr << "対戦の実行に失敗しました: " << e.what() << '\n';
        return 1;
    }
    return 0;
}

/*
{
  "責務": { "leg_to_json": "座席反転対戦の1局の結果を、JSON のオブジェクト1つの文字列へ変換する" },
  "処理": [
    "winner は勝者のプレイヤー番号、引き分けなら null にする",
    "total_pieces、outgoing_attack（添字がプレイヤー番号）、ticks_used を順に入れる"
  ],
  "引数": { "leg": "1局の結果（VersusAutoplayResult）" },
  "戻り値": { "json": "改行を含まない JSON オブジェクトの文字列" },
  "副作用": "なし",
  "エラー": "なし",
  "補足": ["mirrored_versus_report_to_json の normal と mirrored に使う"]
}
*/
std::string leg_to_json(const kadoka::tetris::runtime::VersusAutoplayResult& leg) {
    const std::string winner = leg.winner ? std::to_string(*leg.winner) : std::string("null");
    std::string json = "{";
    json += "\"winner\":" + winner + ",";
    json += "\"total_pieces\":" + std::to_string(leg.total_pieces) + ",";
    json += "\"outgoing_attack\":[" + std::to_string(leg.outgoing_attack[0]) + "," +
            std::to_string(leg.outgoing_attack[1]) + "],";
    json += "\"ticks_used\":" + std::to_string(leg.ticks_used);
    json += "}";
    return json;
}

/*
{
  "責務": { "mirrored_versus_report_to_json": "座席反転の2局対戦の結果を、版付きの1行の JSON 文字列へ変換する" },
  "処理": [
    "mirrored_versus_benchmark_schema_version は 1、mode は cpu-mirrored-versus とする",
    "level、seed、max_pieces、max_ticks は versus_report_to_json と同じ形にする（max_ticks は省略時 null）",
    "normal と mirrored の各局を leg_to_json で並べる",
    "tally は tally_seats の結果（first_wins、second_wins、draws）を入れる"
  ],
  "引数": {
    "options": "実行条件（強さ、seed、max_pieces、max_ticks を使う）",
    "result": "座席反転の2局対戦の結果（run_mirrored_versus の戻り値）"
  },
  "戻り値": { "json": "改行を含まない JSON の1行（末尾の改行は含まない）" },
  "副作用": "なし",
  "エラー": { "std::invalid_argument": "強さが定義外の場合（strength_name から伝播する）" },
  "補足": ["文字列には JSON の特殊文字を含まないため、エスケープは行わない"]
}
*/
std::string mirrored_versus_report_to_json(const CliOptions& options,
                                           const kadoka::tetris::runtime::MirroredVersusResult& result) {
    const kadoka::tetris::runtime::SeatTally tally = kadoka::tetris::runtime::tally_seats(result);
    const std::string max_ticks = options.max_ticks ? std::to_string(*options.max_ticks) : std::string("null");
    std::string json = "{";
    json += "\"mirrored_versus_benchmark_schema_version\":1,";
    json += "\"mode\":\"cpu-mirrored-versus\",";
    json += "\"level\":\"" + strength_name(options.strength) + "\",";
    json += "\"seed\":" + std::to_string(options.seed) + ",";
    json += "\"max_pieces\":" + std::to_string(options.max_pieces) + ",";
    json += "\"max_ticks\":" + max_ticks + ",";
    json += "\"normal\":" + leg_to_json(result.normal) + ",";
    json += "\"mirrored\":" + leg_to_json(result.mirrored) + ",";
    json += "\"tally\":{\"first_wins\":" + std::to_string(tally.first_wins) +
            ",\"second_wins\":" + std::to_string(tally.second_wins) + ",\"draws\":" + std::to_string(tally.draws) + "}";
    json += "}";
    return json;
}

/*
{
  "責務": { "run_mirrored_versus_cli": "--versus-mirrored の指定で、座席反転の2局対戦を実行して JSON を1行出す" },
  "処理": [
    "run_mirrored_versus を seed、強さ、max_pieces、max_ticks（省略時は無制限）で1回実行する",
    "結果を mirrored_versus_report_to_json で JSON にし、末尾に改行を付けて標準出力へ出す"
  ],
  "引数": { "options": "検査済みの実行条件（versus_mirrored が真）" },
  "戻り値": { "exit_code": "成功なら0、実行時の例外なら1" },
  "副作用": { "標準出力": "JSON を1行出す", "標準エラー": "実行時の例外のメッセージを出す" },
  "エラー": { "終了コード1": "実行時に例外が発生した場合" },
  "補足": ["同じ引数には同じ出力を返す"]
}
*/
int run_mirrored_versus_cli(const CliOptions& options) {
    try {
        // 上限が省略されたら、tick の上限を無制限（uint64 の最大値）にする
        const std::uint64_t max_ticks = options.max_ticks.value_or(std::numeric_limits<std::uint64_t>::max());
        const auto result =
            kadoka::tetris::runtime::run_mirrored_versus(options.seed, options.strength, options.max_pieces, max_ticks);
        std::cout << mirrored_versus_report_to_json(options, result) << '\n';
    } catch (const std::exception& e) {
        std::cerr << "座席反転対戦の実行に失敗しました: " << e.what() << '\n';
        return 1;
    }
    return 0;
}

} // namespace

/*
{
  "責務": { "main": "単独ベンチマークまたは対戦1局の CLI を実行し、結果を JSON の1行として標準出力へ出す" },
  "処理": [
    "引数を読み、不正なら使い方を標準エラーに出して終了コード2を返す",
    "--versus が指定されていれば run_versus_cli で対戦1局を実行して返す",
    "games 回、seed + i を使って run_benchmark_game を実行する",
    "結果を build_report で集計し、benchmark_report_to_json で1行の JSON にして標準出力へ出す"
  ],
  "引数": { "argc": "引数の個数", "argv": "引数の配列（--strength、--games、--seed、--max-pieces、--versus、--max-ticks）" },
  "戻り値": { "exit_code": "成功なら0、不正な引数なら2、実行時の例外なら1" },
  "副作用": { "標準出力": "JSON を1行出す", "標準エラー": "不正な引数や実行時の例外のメッセージを出す" },
  "エラー": { "終了コード2": "不正な引数の場合", "終了コード1": "実行時に例外が発生した場合" },
  "補足": ["--help または -h は使い方を標準出力に出し、終了コード0を返す"]
}
*/
int main(int argc, char** argv) {
    CliOptions options;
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

    if (options.versus) {
        return run_versus_cli(options);
    }

    if (options.versus_mirrored) {
        return run_mirrored_versus_cli(options);
    }

    try {
        // ゲームごとに seed + i を使い、同じ入力には同じ結果を返す
        std::vector<BenchmarkGameResult> results;
        results.reserve(static_cast<std::size_t>(options.games));
        for (int i = 0; i < options.games; ++i) {
            const std::uint64_t seed = options.seed + static_cast<std::uint64_t>(i);
            results.push_back(kadoka::tetris::runtime::run_benchmark_game(seed, options.strength, options.max_pieces));
        }

        const BenchmarkSingleReport report = build_report(options, results);
        std::cout << kadoka::tetris::runtime::benchmark_report_to_json(report) << '\n';
    } catch (const std::exception& e) {
        std::cerr << "ベンチマークの実行に失敗しました: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
