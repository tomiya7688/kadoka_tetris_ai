#ifdef _WIN32
#include "windows_test_process.hpp"
#else
#include <sys/wait.h>
#endif

#include <algorithm>

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

namespace {

/*
{
  "責務": { "CliResult": "CLI を1回実行した結果（終了コードと標準出力の全文）を保持する" },
  "フィールド": {
    "exit_code": "プロセスの終了コード。正常終了以外（シグナルなど）は -1",
    "output": "標準出力の全文"
  },
  "副作用": { "なし": "値を保持するだけで外部状態を変更しない" }
}
*/
struct CliResult {
    int exit_code = -1;
    std::string output;
};

/*
{
  "責務": { "Tally": "検査の件数と失敗件数を数える" },
  "フィールド": {
    "checks": "実行した検査の件数",
    "failures": "失敗した検査の件数"
  },
  "副作用": { "標準エラー": "expect が失敗した時に、検査名を標準エラーへ出す" }
}
*/
struct Tally {
    int checks = 0;
    int failures = 0;

    /*
    {
      "責務": { "expect": "1件の検査結果を記録する" },
      "処理": ["checks を1増やす", "ok が偽なら failures を1増やし、what を標準エラーへ出す"],
      "引数": {
        "ok": "検査が成立したか",
        "what": "検査の内容（失敗時の表示用）"
      },
      "戻り値": { "なし": "戻り値はない" },
      "副作用": { "標準エラー": "失敗時に検査名を出す" },
      "エラー": { "なし": "例外を送出しない" }
    }
    */
    void expect(bool ok, const std::string& what) {
        ++checks;
        if (!ok) {
            ++failures;
            std::cerr << "失敗: " << what << '\n';
        }
    }
};

/*
{
  "責務": { "shell_quote": "1つの引数をシェルへ渡せるように単一引用符で囲む" },
  "処理": ["単一引用符で囲み、文字列中の単一引用符は '\\'' の形に置き換える"],
  "引数": { "text": "シェルへ渡す引数の文字列" },
  "戻り値": { "quoted": "シェルの1語として解釈される文字列" },
  "副作用": "なし",
  "エラー": "なし",
  "補足": ["popen で CLI を呼ぶために使う"]
}
*/
std::string shell_quote(const std::string& text) {
    std::string quoted = "'";
    for (const char c : text) {
        if (c == '\'') {
            quoted += "'\\''";
        } else {
            quoted += c;
        }
    }
    quoted += "'";
    return quoted;
}

/*
{
  "責務": { "run_cli": "CLI バイナリを引数付きで実行し、終了コードと標準出力を集める" },
  "処理": [
    "引数を1語ずつ単一引用符で囲み、標準エラーを捨ててシェルで実行する",
    "標準出力を全部読み、終了コードを取り出す"
  ],
  "引数": {
    "binary": "CLI の実行ファイルのパス",
    "args": "CLI へ渡す引数の一覧"
  },
  "戻り値": { "result": "終了コードと標準出力（起動できない時は終了コード -1 と空の出力）" },
  "副作用": { "プロセス": "CLI を1回起動する" },
  "エラー": { "なし": "起動に失敗した場合は終了コード -1 を返す" },
  "補足": ["標準エラーは検査対象にしないため捨てる"]
}
*/
CliResult run_cli(const std::string& binary, const std::vector<std::string>& args) {
#ifdef _WIN32
    const auto result = run_windows_test_process(binary, args, true);
    return {result.exit_code, result.output};
#else
    std::string command = shell_quote(binary);
    for (const auto& arg : args) {
        command += " " + shell_quote(arg);
    }
    command += " 2>/dev/null";

    CliResult result;
    FILE* pipe = popen(command.c_str(), "r");
    if (pipe == nullptr) {
        return result;
    }
    char buffer[4096];
    std::size_t read_size = 0;
    while ((read_size = std::fread(buffer, 1, sizeof buffer, pipe)) > 0) {
        result.output.append(buffer, read_size);
    }
    const int status = pclose(pipe);
    result.exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    return result;
#endif
}

/*
{
  "責務": { "find_int_value": "JSON 文字列から \"key\": に続く整数の値を読む" },
  "処理": [
    "\"key\": を検索し、直後から10進整数として読む",
    "見つからない、または整数として読めない時は値を返さない"
  ],
  "引数": {
    "json": "検索対象の JSON 1行",
    "key": "キー名（引用符は含めない）"
  },
  "戻り値": { "value": "読んだ整数。読めない時は empty" },
  "副作用": "なし",
  "エラー": "なし",
  "補足": ["null や配列の値は整数として読めないため empty を返す"]
}
*/
std::optional<long long> find_int_value(const std::string& json, const std::string& key) {
    const std::string needle = "\"" + key + "\":";
    const auto pos = json.find(needle);
    if (pos == std::string::npos) {
        return std::nullopt;
    }
    const char* begin = json.c_str() + pos + needle.size();
    char* end = nullptr;
    const long long value = std::strtoll(begin, &end, 10);
    if (end == begin) {
        return std::nullopt;
    }
    return value;
}

/*
{
  "責務": { "has_all_keys": "対戦 JSON に必要なキーがすべて含まれるかを確かめる" },
  "処理": ["版、mode、level、seed、max_pieces、winner、total_pieces、outgoing_attack の各キーを順に検索する"],
  "引数": { "json": "検査対象の JSON 1行" },
  "戻り値": { "ok": "全キーが見つかった時は真" },
  "副作用": "なし",
  "エラー": "なし",
  "補足": ["値の範囲は別の検査で確かめる"]
}
*/
bool has_all_keys(const std::string& json) {
    const std::vector<std::string> keys = {
        "versus_benchmark_schema_version",
        "mode",
        "level",
        "seed",
        "max_pieces",
        "winner",
        "total_pieces",
        "outgoing_attack",
    };
    for (const auto& key : keys) {
        if (json.find("\"" + key + "\":") == std::string::npos) {
            return false;
        }
    }
    return true;
}

/*
{
  "責務": { "test_json_keys": "--versus の出力が1行の JSON で、必要なキーと既定の値を含むことを確かめる" },
  "処理": [
    "--strength easy、--seed 1、--max-pieces 100 で実行し、終了コードが0であることを確かめる",
    "出力が改行1つで終わる1行であることを確かめる",
    "全キーと版、mode、level、seed、max_pieces の値が揃うことを確かめる"
  ],
  "引数": {
    "binary": "CLI の実行ファイルのパス",
    "tally": "検査の件数を数える対象"
  },
  "戻り値": { "なし": "戻り値はない" },
  "副作用": { "プロセス": "CLI を1回起動する" },
  "エラー": { "なし": "失敗は tally に記録する" }
}
*/
void test_json_keys(const std::string& binary, Tally& tally) {
    const CliResult run = run_cli(binary, {"--versus", "--strength", "easy", "--seed", "1", "--max-pieces", "100"});
    tally.expect(run.exit_code == 0, "終了コードが0である");

    const auto newline_count = std::count(run.output.begin(), run.output.end(), '\n');
    tally.expect(newline_count == 1, "出力は改行1つで終わる1行である");
    tally.expect(!run.output.empty() && run.output.back() == '\n', "出力の末尾が改行である");
    tally.expect(has_all_keys(run.output), "必要なキーがすべて含まれる");
    tally.expect(run.output.find("\"versus_benchmark_schema_version\":1,") != std::string::npos, "版は1である");
    tally.expect(run.output.find("\"mode\":\"cpu-versus\",") != std::string::npos, "mode は cpu-versus である");
    tally.expect(run.output.find("\"level\":\"easy\",") != std::string::npos, "level は easy である");
    tally.expect(run.output.find("\"seed\":1,") != std::string::npos, "seed は指定値の1である");
    tally.expect(run.output.find("\"max_pieces\":100,") != std::string::npos, "max_pieces は指定値の100である");
}

/*
{
  "責務": { "test_value_ranges": "--versus の出力の値が仕様の範囲に収まることを確かめる" },
  "処理": [
    "total_pieces が0以上、上限の100以下であることを確かめる",
    "winner が null、0、1 のいずれかであることを確かめる",
    "outgoing_attack が2要素の0以上の整数であることを確かめる"
  ],
  "引数": {
    "binary": "CLI の実行ファイルのパス",
    "tally": "検査の件数を数える対象"
  },
  "戻り値": { "なし": "戻り値はない" },
  "副作用": { "プロセス": "CLI を1回起動する" },
  "エラー": { "なし": "失敗は tally に記録する" }
}
*/
void test_value_ranges(const std::string& binary, Tally& tally) {
    const CliResult run = run_cli(binary, {"--versus", "--strength", "easy", "--seed", "1", "--max-pieces", "100"});
    const auto total = find_int_value(run.output, "total_pieces");
    tally.expect(total.has_value() && *total >= 0 && *total <= 100, "total_pieces は0以上100以下の整数である");

    const bool winner_ok = run.output.find("\"winner\":null,") != std::string::npos ||
                           run.output.find("\"winner\":0,") != std::string::npos ||
                           run.output.find("\"winner\":1,") != std::string::npos;
    tally.expect(winner_ok, "winner は null、0、1 のいずれかである");

    const auto pos = run.output.find("\"outgoing_attack\":[");
    bool attack_ok = pos != std::string::npos;
    if (attack_ok) {
        const char* p = run.output.c_str() + pos + std::string("\"outgoing_attack\":[").size();
        char* end = nullptr;
        const long long first = std::strtoll(p, &end, 10);
        attack_ok = end != p && *end == ',';
        p = end + 1;
        const long long second = std::strtoll(p, &end, 10);
        attack_ok = attack_ok && end != p && *end == ']' && first >= 0 && second >= 0;
    }
    tally.expect(attack_ok, "outgoing_attack は0以上の整数2件の配列である");
}

/*
{
  "責務": { "test_same_args_same_output": "同じ引数で実行すると、終了コードと出力が毎回同じになることを確かめる" },
  "処理": [
    "同じ引数で2回実行する",
    "終了コードと標準出力が一致し、出力が空でないことを確かめる"
  ],
  "引数": {
    "binary": "CLI の実行ファイルのパス",
    "tally": "検査の件数を数える対象"
  },
  "戻り値": { "なし": "戻り値はない" },
  "副作用": { "プロセス": "CLI を2回起動する" },
  "エラー": { "なし": "失敗は tally に記録する" }
}
*/
void test_same_args_same_output(const std::string& binary, Tally& tally) {
    const std::vector<std::string> args = {"--versus", "--strength", "normal", "--seed", "7", "--max-pieces", "150"};
    const CliResult first = run_cli(binary, args);
    const CliResult second = run_cli(binary, args);
    tally.expect(first.exit_code == 0 && second.exit_code == 0, "2回とも終了コードが0である");
    tally.expect(!first.output.empty(), "出力が空ではない");
    tally.expect(first.output == second.output, "同じ引数の2回の出力が一致する");
}

/*
{
  "責務": { "test_strengths_accepted": "normal と hard の強さが受け付けられ、level に反映されることを確かめる" },
  "処理": [
    "--strength normal と --strength hard で実行し、終了コードが0であることを確かめる",
    "level が指定した強さの名前になることを確かめる"
  ],
  "引数": {
    "binary": "CLI の実行ファイルのパス",
    "tally": "検査の件数を数える対象"
  },
  "戻り値": { "なし": "戻り値はない" },
  "副作用": { "プロセス": "CLI を2回起動する" },
  "エラー": { "なし": "失敗は tally に記録する" }
}
*/
void test_strengths_accepted(const std::string& binary, Tally& tally) {
    const CliResult normal = run_cli(binary, {"--versus", "--strength", "normal", "--max-pieces", "20"});
    tally.expect(normal.exit_code == 0, "--strength normal で終了コードが0である");
    tally.expect(normal.output.find("\"level\":\"normal\",") != std::string::npos, "normal の level が出力される");

    const CliResult hard = run_cli(binary, {"--versus", "--strength", "hard", "--max-pieces", "20"});
    tally.expect(hard.exit_code == 0, "--strength hard で終了コードが0である");
    tally.expect(hard.output.find("\"level\":\"hard\",") != std::string::npos, "hard の level が出力される");
}

/*
{
  "責務": { "test_invalid_args_exit_two": "不正な引数の時、終了コード2と空の標準出力になることを確かめる" },
  "処理": [
    "強さの名前が不正、max_pieces が0、--games との併用、値付きの --versus、seed が負、の各場合で実行する",
    "どの場合も終了コードが2で、標準出力が空であることを確かめる"
  ],
  "引数": {
    "binary": "CLI の実行ファイルのパス",
    "tally": "検査の件数を数える対象"
  },
  "戻り値": { "なし": "戻り値はない" },
  "副作用": { "プロセス": "CLI を不正な引数の数だけ起動する" },
  "エラー": { "なし": "失敗は tally に記録する" }
}
*/
void test_invalid_args_exit_two(const std::string& binary, Tally& tally) {
    const std::vector<std::vector<std::string>> invalid_cases = {
        {"--versus", "--strength", "bogus"}, {"--versus", "--max-pieces", "0"},
        {"--versus", "--games", "2"},        {"--versus=1"},
        {"--versus", "--seed", "-1"},
    };
    for (const auto& args : invalid_cases) {
        const CliResult run = run_cli(binary, args);
        tally.expect(run.exit_code == 2, "不正な引数で終了コードが2になる: " + args.front());
        tally.expect(run.output.empty(), "不正な引数では標準出力が空である: " + args.front());
    }
}

/*
{
  "責務": { "test_existing_mode_unchanged": "--versus を付けない既存の単独ベンチマークが従来どおり動くことを確かめる" },
  "処理": [
    "--games 1 と --max-pieces 2 で単独ベンチマークを実行する",
    "終了コードが0で、mode が single-level の1行の JSON が出ることを確かめる"
  ],
  "引数": {
    "binary": "CLI の実行ファイルのパス",
    "tally": "検査の件数を数える対象"
  },
  "戻り値": { "なし": "戻り値はない" },
  "副作用": { "プロセス": "CLI を1回起動する" },
  "エラー": { "なし": "失敗は tally に記録する" }
}
*/
void test_existing_mode_unchanged(const std::string& binary, Tally& tally) {
    const CliResult run = run_cli(binary, {"--strength", "easy", "--games", "1", "--max-pieces", "2"});
    tally.expect(run.exit_code == 0, "既存の単独ベンチマークの終了コードが0である");
    tally.expect(run.output.find("\"mode\":\"single-level\"") != std::string::npos, "mode が single-level である");
    tally.expect(run.output.find("\"versus_benchmark_schema_version\"") == std::string::npos,
                 "--versus なしでは対戦の JSON を出さない");
}

/*
{
  "責務": { "test_help_mentions_versus": "--help の使い方に --versus が載ることを確かめる" },
  "処理": ["--help で実行し、終了コードが0で出力に --versus を含むことを確かめる"],
  "引数": {
    "binary": "CLI の実行ファイルのパス",
    "tally": "検査の件数を数える対象"
  },
  "戻り値": { "なし": "戻り値はない" },
  "副作用": { "プロセス": "CLI を1回起動する" },
  "エラー": { "なし": "失敗は tally に記録する" }
}
*/
void test_help_mentions_versus(const std::string& binary, Tally& tally) {
    const CliResult run = run_cli(binary, {"--help"});
    tally.expect(run.exit_code == 0, "--help の終了コードが0である");
    tally.expect(run.output.find("--versus") != std::string::npos, "使い方に --versus が含まれる");
}

/*
{
  "責務": { "test_max_ticks_limits_ticks_used": "--max-ticks 60 で、ticks_used が上限以下で、上限の値が max_ticks に出ることを確かめる" },
  "処理": [
    "--max-ticks 60 で実行し、終了コードが0であることを確かめる",
    "max_ticks が指定値の60で出ることを確かめる",
    "ticks_used が上限以下であることを確かめる。easy の行動間隔6は60の約数なので、ちょうど60になる"
  ],
  "引数": {
    "binary": "CLI の実行ファイルのパス",
    "tally": "検査の件数を数える対象"
  },
  "戻り値": { "なし": "戻り値はない" },
  "副作用": { "プロセス": "CLI を1回起動する" },
  "エラー": { "なし": "失敗は tally に記録する" }
}
*/
void test_max_ticks_limits_ticks_used(const std::string& binary, Tally& tally) {
    const CliResult run =
        run_cli(binary, {"--versus", "--strength", "easy", "--seed", "1", "--max-pieces", "100", "--max-ticks", "60"});
    tally.expect(run.exit_code == 0, "--max-ticks 60 で終了コードが0である");
    tally.expect(find_int_value(run.output, "max_ticks") == std::optional<long long>(60),
                 "max_ticks は指定値の60である");
    const auto ticks = find_int_value(run.output, "ticks_used");
    tally.expect(ticks.has_value() && *ticks >= 1 && *ticks <= 60, "ticks_used は1以上60以下である");
    tally.expect(ticks == std::optional<long long>(60), "easy の行動間隔は60の約数なので、ticks_used は60になる");
}

/*
{
  "責務": { "test_max_ticks_null_by_default": "--max-ticks を省略した時、max_ticks が null で、ticks_used が出ることを確かめる" },
  "処理": [
    "--max-ticks を付けずに実行し、終了コードが0であることを確かめる",
    "max_ticks が null であることを確かめる",
    "ticks_used が1以上の整数として出ることを確かめる"
  ],
  "引数": {
    "binary": "CLI の実行ファイルのパス",
    "tally": "検査の件数を数える対象"
  },
  "戻り値": { "なし": "戻り値はない" },
  "副作用": { "プロセス": "CLI を1回起動する" },
  "エラー": { "なし": "失敗は tally に記録する" }
}
*/
void test_max_ticks_null_by_default(const std::string& binary, Tally& tally) {
    const CliResult run = run_cli(binary, {"--versus", "--strength", "easy", "--seed", "1", "--max-pieces", "100"});
    tally.expect(run.exit_code == 0, "--max-ticks なしで終了コードが0である");
    tally.expect(run.output.find("\"max_ticks\":null}") != std::string::npos, "max_ticks は null である");
    const auto ticks = find_int_value(run.output, "ticks_used");
    tally.expect(ticks.has_value() && *ticks >= 1, "ticks_used は1以上の整数である");
}

/*
{
  "責務": { "test_max_ticks_invalid_exit_two": "--max-ticks が0、負、不正、値の欠落の時、終了コード2と空の標準出力になることを確かめる" },
  "処理": [
    "0、文字列、値の欠落の各場合で --versus と一緒に実行する",
    "どの場合も終了コードが2で、標準出力が空であることを確かめる"
  ],
  "引数": {
    "binary": "CLI の実行ファイルのパス",
    "tally": "検査の件数を数える対象"
  },
  "戻り値": { "なし": "戻り値はない" },
  "副作用": { "プロセス": "CLI を不正な引数の数だけ起動する" },
  "エラー": { "なし": "失敗は tally に記録する" }
}
*/
void test_max_ticks_invalid_exit_two(const std::string& binary, Tally& tally) {
    const std::vector<std::vector<std::string>> invalid_cases = {
        {"--versus", "--max-ticks", "0"},
        {"--versus", "--max-ticks", "x"},
        {"--versus", "--max-ticks", "-1"},
        {"--versus", "--max-ticks"},
    };
    for (const auto& args : invalid_cases) {
        const CliResult run = run_cli(binary, args);
        tally.expect(run.exit_code == 2, "--max-ticks の不正な値で終了コードが2になる: " + args.back());
        tally.expect(run.output.empty(), "--max-ticks の不正な値では標準出力が空である: " + args.back());
    }
}

} // namespace

/*
{
  "責務": { "main": "CLI の --versus 出力を検査するテストを実行し、失敗件数を終了コードで返す" },
  "処理": [
    "引数1があればそれを CLI の実行ファイルのパスとし、無ければ build-cpp/kadoka_tetris_benchmark_cli を使う",
    "各テスト関数を実行し、検査件数と失敗件数を標準出力へ出す"
  ],
  "引数": { "argc": "引数の個数", "argv": "引数の配列（省略可能な実行ファイルのパス）" },
  "戻り値": { "exit_code": "失敗が無ければ0、失敗があれば1" },
  "副作用": { "標準出力": "検査件数と失敗件数を出す", "プロセス": "CLI を複数回起動する" },
  "エラー": { "なし": "例外は送出しない" },
  "補足": ["CMake の ctest から、引数1で kadoka_tetris_benchmark_cli の実行ファイルのパスを受け取る", "引数が無い時は build-cpp/kadoka_tetris_benchmark_cli を使う"]
}
*/
#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
    const std::string binary = argc > 1 ? test_utf8(argv[1]) : std::string("build-cpp/kadoka_tetris_benchmark_cli");
#else
int main(int argc, char** argv) {
    const std::string binary = argc > 1 ? argv[1] : std::string("build-cpp/kadoka_tetris_benchmark_cli");
#endif
    Tally tally;
    test_json_keys(binary, tally);
    test_value_ranges(binary, tally);
    test_same_args_same_output(binary, tally);
    test_strengths_accepted(binary, tally);
    test_invalid_args_exit_two(binary, tally);
    test_existing_mode_unchanged(binary, tally);
    test_help_mentions_versus(binary, tally);
    test_max_ticks_limits_ticks_used(binary, tally);
    test_max_ticks_null_by_default(binary, tally);
    test_max_ticks_invalid_exit_two(binary, tally);

    std::cout << "検査 " << tally.checks << " 件、失敗 " << tally.failures << " 件\n";
    return tally.failures == 0 ? 0 : 1;
}
