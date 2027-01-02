#include <sys/wait.h>
#include <cstddef>
#include <cstdio>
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
  "責務": { "run_cli": "強さ比較の実行ファイルを引数付きで1回起動し、終了コードと標準出力を得る" },
  "処理": [
    "実行ファイルと引数を連結し、標準エラーを捨てて popen で起動する",
    "標準出力を全部読み、pclose の終了状態から終了コードを求める"
  ],
  "引数": {
    "binary": "強さ比較の実行ファイルのパス",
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
  "責務": { "test_same_seed_gives_same_output": "同じ seed と上限で2回実行すると、終了コードと出力が一致することを確かめる" },
  "処理": [
    "--games 1 --seed 3 --max-pieces 10 で CLI を2回起動する",
    "両方の終了コードが 0 で、標準出力が空でなく、1行の比較 JSON であることを確かめる",
    "2回の標準出力が完全に一致することを確かめる"
  ],
  "引数": { "binary": "強さ比較の実行ファイルのパス" },
  "戻り値": { "failures": "この検査の失敗件数（成立なら 0、失敗なら 1）" },
  "副作用": { "プロセス": "CLI を2回起動する", "標準エラー": "失敗時に検査名を出す" },
  "エラー": { "なし": "検査の失敗は戻り値で返し、例外を送出しない" },
  "補足": ["小さな上限（10 配置）にして実行時間を抑える"]
}
*/
int test_same_seed_gives_same_output(const std::string& binary) {
    const std::string args = "--games 1 --seed 3 --max-pieces 10";
    const CliResult first = run_cli(binary, args);
    const CliResult second = run_cli(binary, args);

    int failures = 0;
    const bool ok = first.exit_code == 0 && second.exit_code == 0 && !first.output.empty() &&
                    first.output.find("\"mode\":\"comparison\"") != std::string::npos && first.output == second.output;
    if (!ok) {
        ++failures;
        std::cerr << "失敗: 同じ seed の2回の実行で結果が一致しない、または終了コードが0ではない\n";
    }
    return failures;
}

} // namespace

/*
{
  "責務": { "main": "強さ比較の CLI が同じ seed で決定的に動くことを確かめる" },
  "処理": [
    "argv[1] に強さ比較の実行ファイルのパスを受け取る",
    "test_same_seed_gives_same_output を実行し、失敗件数を数える",
    "失敗が無ければ 0、あれば 1 を返す"
  ],
  "引数": {
    "argc": "引数の個数。実行ファイルのパスが必要",
    "argv": "argv[1] は強さ比較の実行ファイルのパス"
  },
  "戻り値": { "exit_code": "検査が成立すれば 0、失敗があれば 1、引数不足は 2" },
  "副作用": { "プロセス": "強さ比較の CLI を2回起動する" },
  "エラー": { "引数不足": "パスが無ければ標準エラーへ使い方を出して 2 を返す" }
}
*/
int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "使い方: cpu_strength_compare_test <強さ比較の実行ファイル>\n";
        return 2;
    }
    const std::string binary = argv[1];
    const int failures = test_same_seed_gives_same_output(binary);
    std::cout << "cpu_strength_compare_test: " << (1 - failures) << "/1 件成功\n";
    return failures == 0 ? 0 : 1;
}
