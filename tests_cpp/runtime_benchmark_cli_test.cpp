#include <sys/wait.h>

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>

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
  "責務": { "run_cli": "ベンチマーク実行ファイルを引数付きで1回起動し、終了コードと標準出力を得る" },
  "処理": [
    "実行ファイルと引数を連結し、標準エラーを捨てて popen で起動する",
    "標準出力を全部読み、pclose の終了状態から終了コードを求める"
  ],
  "引数": {
    "binary": "ベンチマーク実行ファイルのパス",
    "args": "コマンドライン引数の列（空白区切りのまま渡す）"
  },
  "戻り値": { "result": "終了コードと標準出力の全文。起動できない時は exit_code が -1" },
  "副作用": { "プロセス": "子プロセスを1つ起動して終了を待つ" },
  "エラー": { "起動失敗": "popen が失敗した時は exit_code を -1 のまま返す" }
}
*/
CliResult run_cli(const std::string& binary, const std::string& args) {
    CliResult result;
    const std::string command = shell_quote(binary) + " " + args + " 2>/dev/null";
    FILE* pipe = popen(command.c_str(), "r");
    if (pipe == nullptr) {
        return result;
    }
    char buffer[4096];
    std::size_t read_count = 0;
    while ((read_count = std::fread(buffer, 1, sizeof(buffer), pipe)) > 0) {
        result.output.append(buffer, read_count);
    }
    const int status = pclose(pipe);
    if (status != -1 && WIFEXITED(status)) {
        result.exit_code = WEXITSTATUS(status);
    }
    return result;
}

/*
{
  "責務": { "extract_checksum": "出力 JSON から trace_checksum の値（16進の文字列）を取り出す" },
  "処理": [
    "キー \"trace_checksum\":\" の位置を探す",
    "次の引用符までの文字列を返す",
    "キーが無ければ空文字列を返す"
  ],
  "引数": { "output": "ベンチマークの標準出力の全文" },
  "戻り値": { "checksum": "16進の checksum 文字列。見つからなければ空" },
  "副作用": "なし",
  "エラー": "なし",
  "補足": ["JSON の厳密な解析はせず、このキーの値だけを見る"]
}
*/
std::string extract_checksum(const std::string& output) {
    const std::string key = "\"trace_checksum\":\"";
    const auto start = output.find(key);
    if (start == std::string::npos) {
        return "";
    }
    const auto value_start = start + key.size();
    const auto value_end = output.find('"', value_start);
    if (value_end == std::string::npos) {
        return "";
    }
    return output.substr(value_start, value_end - value_start);
}

/*
{
  "責務": { "test_success_output_shape": "正常な実行の標準出力が、1行の JSON で既定のキーをすべて持つことを確かめる" },
  "処理": [
    "小さい固定引数で実行し、終了コード 0 を確かめる",
    "出力が改行1つで終わる1行であることを確かめる",
    "scope、入力値の反映、中央値のキー、trace_checksum の存在を確かめる"
  ],
  "引数": {
    "tally": "検査の件数を記録する",
    "binary": "ベンチマーク実行ファイルのパス"
  },
  "戻り値": { "なし": "戻り値はない" },
  "副作用": { "プロセス": "ベンチマークを1回起動する" },
  "エラー": { "なし": "検査の失敗は tally に記録する" }
}
*/
void test_success_output_shape(Tally& tally, const std::string& binary) {
    const CliResult result = run_cli(binary, "--seed 123 --games 2 --ticks 16 --warmup 0 --repeats 3");
    tally.expect(result.exit_code == 0, "正常な引数で終了コード 0 になる");
    tally.expect(result.output.size() >= 2 && result.output.back() == '\n', "出力は改行で終わる");
    const auto newline_count = std::count(result.output.begin(), result.output.end(), '\n');
    tally.expect(newline_count == 1, "出力は1行だけである");
    tally.expect(result.output.find("\"scope\":\"native_headless_baseline\"") != std::string::npos,
                 "scope が native_headless_baseline である");
    tally.expect(result.output.find("\"seed\":123,") != std::string::npos, "seed が入力値を反映する");
    tally.expect(result.output.find("\"games\":2,") != std::string::npos, "games が入力値を反映する");
    tally.expect(result.output.find("\"ticks_per_game\":16,") != std::string::npos,
                 "ticks_per_game が入力値を反映する");
    tally.expect(result.output.find("\"warmup\":0,") != std::string::npos, "warmup が入力値を反映する");
    tally.expect(result.output.find("\"repeats\":3,") != std::string::npos, "repeats が入力値を反映する");
    tally.expect(result.output.find("\"median_startup_ms\":") != std::string::npos, "起動時間の中央値がある");
    tally.expect(result.output.find("\"median_observations_per_second\":") != std::string::npos,
                 "観測の中央値がある");
    tally.expect(result.output.find("\"median_tick_advances_per_second\":") != std::string::npos,
                 "tick 進行の中央値がある");
    tally.expect(result.output.find("\"median_decision_roundtrips_per_second\":") != std::string::npos,
                 "判断の往復の中央値がある");
    tally.expect(result.output.find("\"median_fixed_horizon_episodes_per_second\":") != std::string::npos,
                 "エピソードの中央値がある");
    tally.expect(!extract_checksum(result.output).empty(), "trace_checksum がある");
}

/*
{
  "責務": { "test_checksum_is_deterministic": "同じ引数で実行した2回の trace_checksum が一致し、seed の違いで変わることを確かめる" },
  "処理": [
    "同じ引数で2回実行し、checksum が一致することを確かめる",
    "seed だけを変えて実行し、checksum が変わることを確かめる"
  ],
  "引数": {
    "tally": "検査の件数を記録する",
    "binary": "ベンチマーク実行ファイルのパス"
  },
  "戻り値": { "なし": "戻り値はない" },
  "副作用": { "プロセス": "ベンチマークを3回起動する" },
  "エラー": { "なし": "検査の失敗は tally に記録する" }
}
*/
void test_checksum_is_deterministic(Tally& tally, const std::string& binary) {
    const std::string args = "--seed 7 --games 2 --ticks 32 --warmup 0 --repeats 2";
    const CliResult first = run_cli(binary, args);
    const CliResult second = run_cli(binary, args);
    const CliResult other_seed = run_cli(binary, "--seed 8 --games 2 --ticks 32 --warmup 0 --repeats 2");
    tally.expect(!extract_checksum(first.output).empty(), "1回目の trace_checksum がある");
    tally.expect(extract_checksum(first.output) == extract_checksum(second.output),
                 "同じ引数なら trace_checksum が一致する");
    tally.expect(extract_checksum(first.output) != extract_checksum(other_seed.output),
                 "seed が違えば trace_checksum が変わる");
}

/*
{
  "責務": { "test_invalid_arguments_exit_2": "不正な引数はすべて終了コード 2 で拒否されることを確かめる" },
  "処理": [
    "範囲外の値（games、ticks、warmup、repeats）を与えて終了コード 2 を確かめる",
    "数値でない値、負の値、値の無い指定、未知の指定を与えて終了コード 2 を確かめる",
    "seed の範囲が溢れる組み合わせで終了コード 2 を確かめる"
  ],
  "引数": {
    "tally": "検査の件数を記録する",
    "binary": "ベンチマーク実行ファイルのパス"
  },
  "戻り値": { "なし": "戻り値はない" },
  "副作用": { "プロセス": "ベンチマークを複数回起動する" },
  "エラー": { "なし": "検査の失敗は tally に記録する" }
}
*/
void test_invalid_arguments_exit_2(Tally& tally, const std::string& binary) {
    const char* cases[] = {
        "--games 0",
        "--games 65",
        "--ticks 0",
        "--ticks 1000001",
        "--warmup 11",
        "--repeats 0",
        "--repeats 22",
        "--seed abc",
        "--seed -1",
        "--seed",
        "--bogus 1",
        "--seed 18446744073709551615 --games 2",
    };
    for (const char* args : cases) {
        const CliResult result = run_cli(binary, args);
        tally.expect(result.exit_code == 2, std::string("不正な引数が終了コード 2 になる: ") + args);
    }
}

/*
{
  "責務": { "test_help_exits_0": "--help が使い方を標準出力へ出し、終了コード 0 で終わることを確かめる" },
  "処理": [
    "--help で実行して終了コード 0 を確かめる",
    "標準出力に Usage の行があることを確かめる"
  ],
  "引数": {
    "tally": "検査の件数を記録する",
    "binary": "ベンチマーク実行ファイルのパス"
  },
  "戻り値": { "なし": "戻り値はない" },
  "副作用": { "プロセス": "ベンチマークを1回起動する" },
  "エラー": { "なし": "検査の失敗は tally に記録する" }
}
*/
void test_help_exits_0(Tally& tally, const std::string& binary) {
    const CliResult result = run_cli(binary, "--help");
    tally.expect(result.exit_code == 0, "--help は終了コード 0 になる");
    tally.expect(result.output.find("Usage: kadoka_tetris_runtime_benchmark") != std::string::npos,
                 "--help は使い方を標準出力へ出す");
}

} // namespace

/*
{
  "責務": { "main": "ヘッドレス実行ベンチマークの CLI 契約（出力の形、決定性、不正な引数の拒否）を確かめる" },
  "処理": [
    "argv[1] にベンチマーク実行ファイルのパスを受け取る",
    "各検査を実行し、失敗件数を数える",
    "失敗が無ければ 0、あれば 1 を返す"
  ],
  "引数": {
    "argc": "引数の個数。実行ファイルのパスが必要",
    "argv": "argv[1] はベンチマーク実行ファイルのパス"
  },
  "戻り値": { "exit_code": "全検査が成立すれば 0、失敗があれば 1、引数不足は 2" },
  "副作用": { "プロセス": "ベンチマークを複数回起動する" },
  "エラー": { "引数不足": "パスが無ければ標準エラーへ使い方を出して 2 を返す" }
}
*/
int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "使い方: runtime_benchmark_cli_test <ベンチマーク実行ファイル>\n";
        return 2;
    }
    const std::string binary = argv[1];
    Tally tally;
    test_success_output_shape(tally, binary);
    test_checksum_is_deterministic(tally, binary);
    test_invalid_arguments_exit_2(tally, binary);
    test_help_exits_0(tally, binary);
    std::cout << "runtime_benchmark_cli_test: " << (tally.checks - tally.failures) << "/" << tally.checks << " 件成功\n";
    return tally.failures == 0 ? 0 : 1;
}
