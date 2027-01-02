#include <cstddef>
#include <cstdio>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

// CLI の内部関数を検査するため、main を別名にして benchmark の実装を同じ翻訳単位へ取り込む
#define main kadoka_benchmark_cli_main
#include "../app/benchmark/main_benchmark.cpp"
#undef main

namespace {

/*
{
  "責務": { "check": "条件が偽なら失敗として数え、標準エラーへ場所を出す" },
  "処理": ["条件を評価し、偽なら失敗数を1増やして表示する"],
  "引数": { "condition": "確認する条件", "label": "失敗時に表示する名前", "failures": "失敗数の集計先" },
  "戻り値": "なし",
  "副作用": { "failures": "偽の時に増える", "標準エラー": "偽の時に名前を出す" },
  "エラー": "例外を送出しない",
  "補足": ["assert と違い NDEBUG の影響を受けない"]
}
*/
void check(bool condition, const char* label, int& failures) {
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "FAILED: %s\n", label);
    }
}

/*
{
  "責務": { "parse_tokens": "引数の並びを parse_args へ渡し、読み取った実行条件を返す" },
  "処理": ["先頭にプログラム名を付けて argv の形にし、parse_args を呼ぶ"],
  "引数": { "tokens": "オプションと値の並び（プログラム名は含まない）" },
  "戻り値": { "options": "読み取った実行条件（CliOptions）" },
  "副作用": "なし",
  "エラー": { "std::invalid_argument": "parse_args から伝播する" },
  "補足": ["文字列の実体は tokens が保持する間だけ有効"]
}
*/
CliOptions parse_tokens(std::vector<std::string> tokens) {
    std::vector<char*> argv;
    argv.push_back(const_cast<char*>("kadoka_tetris_benchmark"));
    for (std::string& token : tokens) {
        argv.push_back(token.data());
    }
    return parse_args(static_cast<int>(argv.size()), argv.data());
}

/*
{
  "責務": { "parse_rejects": "引数の並びが parse_args で不正として例外になるかを返す" },
  "処理": ["parse_tokens を呼び、std::invalid_argument が出れば true を返す"],
  "引数": { "tokens": "オプションと値の並び" },
  "戻り値": { "rejected": "invalid_argument が出たら true" },
  "副作用": "なし",
  "エラー": "例外を送出しない（他の例外は呼び出し元へ伝播する）",
  "補足": ["不正な組み合わせの検査に使う"]
}
*/
bool parse_rejects(std::vector<std::string> tokens) {
    try {
        (void)parse_tokens(std::move(tokens));
        return false;
    } catch (const std::invalid_argument&) {
        return true;
    }
}

/*
{
  "責務": { "count_char": "文字列に含まれる指定文字の個数を数える" },
  "処理": ["先頭から順に比べ、一致した個数を返す"],
  "引数": { "text": "調べる文字列", "c": "数える文字" },
  "戻り値": { "count": "一致した個数" },
  "副作用": "なし",
  "エラー": "例外を送出しない",
  "補足": ["JSON の波かっこの釣り合い検査に使う"]
}
*/
std::size_t count_char(const std::string& text, char c) {
    std::size_t count = 0;
    for (const char ch : text) {
        if (ch == c) {
            ++count;
        }
    }
    return count;
}

} // namespace

int main() {
    int failures = 0;

    // 既定の --versus-mirrored は、他の値を変えずに座席反転の指定だけを立てる
    {
        const CliOptions options = parse_tokens({"--versus-mirrored", "--seed", "3"});
        check(options.versus_mirrored, "--versus-mirrored sets versus_mirrored", failures);
        check(!options.versus, "--versus-mirrored does not set versus", failures);
        check(options.seed == 3, "--seed is read together with --versus-mirrored", failures);
    }

    // --versus-mirrored と --games の同時指定は例外（CLI では終了コード2）
    check(parse_rejects({"--versus-mirrored", "--games", "2"}), "--versus-mirrored with --games is rejected", failures);
    check(parse_rejects({"--games=2", "--versus-mirrored"}), "--games=N before --versus-mirrored is rejected",
          failures);
    {
        std::vector<std::string> tokens{"--versus-mirrored", "--games", "2"};
        std::vector<char*> argv;
        argv.push_back(const_cast<char*>("kadoka_tetris_benchmark"));
        for (std::string& token : tokens) {
            argv.push_back(token.data());
        }
        const int code = kadoka_benchmark_cli_main(static_cast<int>(argv.size()), argv.data());
        check(code == 2, "main returns exit code 2 for --versus-mirrored with --games", failures);
    }

    // 値を取らないオプションに = で値を付けた場合と、--versus との同時指定は例外
    check(parse_rejects({"--versus-mirrored=1"}), "--versus-mirrored=value is rejected", failures);
    check(parse_rejects({"--versus", "--versus-mirrored"}), "--versus with --versus-mirrored is rejected", failures);

    // 既存の --versus の指定は、座席反転の指定に影響されない
    {
        const CliOptions options = parse_tokens({"--versus", "--max-ticks", "500"});
        check(options.versus && !options.versus_mirrored, "--versus alone keeps versus_mirrored false", failures);
        check(options.max_ticks.has_value() && *options.max_ticks == 500, "--max-ticks is read for --versus", failures);
    }

    // 出力は改行を含まない1行の JSON で、波かっこが釣り合い、版と mode を持つ
    {
        CliOptions options{};
        options.strength = kadoka::tetris::CpuStrength::Easy;
        options.seed = 1;
        options.max_pieces = 20;
        const kadoka::tetris::runtime::MirroredVersusResult result =
            kadoka::tetris::runtime::run_mirrored_versus(options.seed, options.strength, options.max_pieces, 100000);
        const std::string json = mirrored_versus_report_to_json(options, result);

        check(json.find('\n') == std::string::npos, "JSON contains no newline", failures);
        check(!json.empty() && json.front() == '{' && json.back() == '}', "JSON is wrapped in braces", failures);
        check(count_char(json, '{') == count_char(json, '}'), "JSON braces are balanced", failures);
        check(json.rfind("{\"mirrored_versus_benchmark_schema_version\":1,", 0) == 0,
              "JSON starts with the schema version", failures);
        check(json.find("\"mode\":\"cpu-mirrored-versus\"") != std::string::npos, "JSON has the mode", failures);
        check(json.find("\"max_ticks\":null") != std::string::npos, "max_ticks is null when omitted", failures);
        check(json.find("\"normal\":{") != std::string::npos, "JSON has the normal leg", failures);
        check(json.find("\"mirrored\":{") != std::string::npos, "JSON has the mirrored leg", failures);
        check(json.find("\"tally\":{") != std::string::npos, "JSON has the tally", failures);

        const kadoka::tetris::runtime::SeatTally tally = kadoka::tetris::runtime::tally_seats(result);
        check(tally.first_wins + tally.second_wins + tally.draws == 2, "tally counts both legs", failures);
    }

    // run_mirrored_versus_cli は1行の JSON を標準出力へ出し、終了コード0を返す
    {
        std::ostringstream captured;
        std::streambuf* original = std::cout.rdbuf(captured.rdbuf());
        const CliOptions options = parse_tokens({"--versus-mirrored", "--max-ticks", "100000", "--max-pieces", "20"});
        const int code = run_mirrored_versus_cli(options);
        std::cout.rdbuf(original);

        const std::string out = captured.str();
        check(code == 0, "run_mirrored_versus_cli returns 0", failures);
        check(!out.empty() && out.back() == '\n', "output ends with one newline", failures);
        check(!out.empty() && out.find('\n') == out.size() - 1, "output is a single line", failures);
        check(out.find("\"max_ticks\":100000") != std::string::npos, "max_ticks value is printed", failures);
    }

    if (failures != 0) {
        std::fprintf(stderr, "%d 件の検査に失敗しました\n", failures);
        return 1;
    }
    std::printf("mirrored_versus_cli tests passed\n");
    return 0;
}
