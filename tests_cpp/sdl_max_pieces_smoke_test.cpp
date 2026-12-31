#ifdef _WIN32
#include "windows_test_process.hpp"
#include <sstream>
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
  "責務": "--versus --max-pieces の煙テストを1件実行し、結果を標準エラーへ出す",
  "処理": [
    "mode が valid なら --max-pieces 50 を付けて実行し、終了コード 0 を期待する",
    "mode が invalid なら --max-pieces 0 を付けて実行し、終了コード 2 を期待する",
    "期待と異なれば標準エラーへ理由を出す"
  ],
  "引数": {
    "app_path": "SDL アプリの実行ファイルのパス",
    "mode": "valid（有効値の検査）または invalid（不正値の検査）"
  },
  "戻り値": "期待どおりなら true、期待と異なれば false",
  "副作用": "アプリを子プロセスとして1回実行する",
  "エラー": "mode が valid と invalid のどちらでもない場合は false を返す",
  "補足": "有効値は --frames 600 と --seed 7 を付けて、描画を続けたまま決着させる"
}
*/
bool check_max_pieces(const std::string& app_path, const std::string& mode) {
    if (mode == "valid") {
        const int code = run_sdl_app(app_path, "--versus --max-pieces 50 --frames 600 --seed 7");
        if (code != 0) {
            std::cerr << "失敗: 有効な --max-pieces 50 の終了コードが 0 ではありません: " << code << '\n';
            return false;
        }
        return true;
    }
    if (mode == "invalid") {
        const int code = run_sdl_app(app_path, "--versus --max-pieces 0");
        if (code != 2) {
            std::cerr << "失敗: 不正な --max-pieces 0 の終了コードが 2 ではありません: " << code << '\n';
            return false;
        }
        return true;
    }
    std::cerr << "失敗: 未知の mode です: " << mode << '\n';
    return false;
}

} // namespace

/*
{
  "責務": "SDL アプリの --max-pieces の煙テストを、mode に応じて1件実行する",
  "処理": [
    "引数が2つ（アプリのパスと mode）あるか確かめる",
    "check_max_pieces を呼び、結果を終了コードへ変える"
  ],
  "引数": {
    "argc": "引数の個数（アプリのパスと mode の2つが必要）",
    "argv": "argv[1] はアプリのパス、argv[2] は valid または invalid"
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
        std::cerr << "使い方: kadoka_tetris_sdl_max_pieces_smoke_tests <アプリのパス> valid|invalid\n";
        return 1;
    }
#ifdef _WIN32
    return check_max_pieces(test_utf8(argv[1]), test_utf8(argv[2])) ? 0 : 1;
#else
    return check_max_pieces(argv[1], argv[2]) ? 0 : 1;
#endif
}
