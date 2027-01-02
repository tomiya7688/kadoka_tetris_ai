#ifdef _WIN32
#include "windows_test_process.hpp"
#include <sstream>
#include <vector>
#else
#include <sys/wait.h>
#endif

#include <cstdlib>
#include <iostream>
#include <string>

namespace {

/*
{
  "責務": "SDL アプリを1回実行し、その終了コードを返す",
  "処理": [
    "SDL_VIDEODRIVER=dummy を付けて、app_path と引数列を1つのコマンドにする",
    "std::system でコマンドを実行し、正常終了なら終了コードを取り出す"
  ],
  "引数": {
    "app_path": "SDL アプリの実行ファイルのパス",
    "args": "アプリへ渡す引数の並び（シェルの書式のまま）"
  },
  "戻り値": "正常終了した時はその終了コード。シグナルなどで終了した時は -1",
  "副作用": "アプリを子プロセスとして1回実行する。ウィンドウは dummy ドライバで開く",
  "エラー": "std::system が失敗した場合は -1 を返す",
  "補足": "app_path はシングルクォートで囲む。空白を含むパスでも1つの引数として扱うため"
}
*/
int run_sdl_app(const std::string& app_path, const std::string& args) {
#ifdef _WIN32
    std::istringstream stream(args);
    std::vector<std::string> arguments;
    for (std::string argument; stream >> argument;)
        arguments.push_back(argument);
    return run_windows_test_process(app_path, arguments, false).exit_code;
#else
    const std::string command = "SDL_VIDEODRIVER=dummy '" + app_path + "' " + args;
    const int status = std::system(command.c_str());
    if (status == -1 || !WIFEXITED(status)) {
        return -1;
    }
    return WEXITSTATUS(status);
#endif
}

/*
{
  "責務": "--versus の勝者・DRAW の煙テストを1件実行し、終了コードが 0 であることを確かめる",
  "処理": [
    "mode が winner なら --seed 1 で実行する（CLI の結果は勝者ありの対戦）",
    "mode が draw なら --seed 2 と --max-pieces 100 で実行する（CLI の結果は両者が上限に達する引き分け）",
    "どちらも --frames 3000 を付けて、描画を続けたまま決着させてから正常終了させる",
    "終了コードが 0 でなければ標準エラーへ理由を出す"
  ],
  "引数": {
    "app_path": "SDL アプリの実行ファイルのパス",
    "mode": "winner（勝者の対戦）または draw（引き分けの対戦）"
  },
  "戻り値": "終了コードが 0 なら true、それ以外は false",
  "副作用": "アプリを子プロセスとして1回実行する。失敗時は標準エラーへ出す",
  "エラー": "mode が winner と draw のどちらでもない場合は false を返す",
  "補足": "アプリは表示の文字列を標準出力へ出さないため、この検査では勝者表示と DRAW 表示が1回ずつ出たことは確かめられない。確かめるには表示の文字列を外から読める出力が要る"
}
*/
bool check_versus_result(const std::string& app_path, const std::string& mode) {
    std::string args;
    if (mode == "winner") {
        args = "--versus --seed 1 --max-pieces 100 --frames 3000";
    } else if (mode == "draw") {
        args = "--versus --seed 2 --max-pieces 100 --frames 3000";
    } else {
        std::cerr << "失敗: 未知の mode です: " << mode << '\n';
        return false;
    }
    const int code = run_sdl_app(app_path, args);
    if (code != 0) {
        std::cerr << "失敗: --versus (" << mode << ") の終了コードが 0 ではありません: " << code << '\n';
        return false;
    }
    return true;
}

} // namespace

/*
{
  "責務": "SDL アプリの --versus 勝者・DRAW の煙テストを、mode に応じて1件実行する",
  "処理": [
    "引数が2つ（アプリのパスと mode）あるか確かめる",
    "check_versus_result を呼び、結果を終了コードへ変える"
  ],
  "引数": {
    "argc": "引数の個数（アプリのパスと mode の2つが必要）",
    "argv": "argv[1] はアプリのパス、argv[2] は winner または draw"
  },
  "戻り値": "全て期待どおりなら 0、それ以外は 1",
  "副作用": "アプリを子プロセスとして1回実行する。失敗時は標準エラーへ理由を出す",
  "エラー": "引数が足りない場合は使い方を標準エラーへ出して 1 を返す"
}
*/
#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    if (argc != 3) {
        std::cerr << "使い方: kadoka_tetris_sdl_versus_result_smoke_tests <アプリのパス> winner|draw\n";
        return 1;
    }
#ifdef _WIN32
    return check_versus_result(test_utf8(argv[1]), test_utf8(argv[2])) ? 0 : 1;
#else
    return check_versus_result(argv[1], argv[2]) ? 0 : 1;
#endif
}
