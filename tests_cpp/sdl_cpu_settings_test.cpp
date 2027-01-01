#include "sdl_cpu_settings.hpp"

#include "kadoka/tetris/runtime/config_file.hpp"
#include "kadoka/tetris/runtime/cpu_config.hpp"
#include "kadoka/tetris/runtime/data_paths.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <system_error>

using namespace kadoka::tetris;

namespace {

/*
{
  "責務": { "check": "条件が偽なら失敗を表示し、失敗件数を1増やす" },
  "処理": ["条件が偽なら名前付きで標準エラーに出す", "失敗件数を加算する"],
  "引数": {
    "ok": "検査結果",
    "name": "検査の名前",
    "failures": "失敗件数の集計先"
  },
  "戻り値": {},
  "副作用": { "標準エラー": "条件が偽のとき失敗の内容を出力する" }
}
*/
void check(bool ok, const std::string& name, int& failures) {
    // 条件が偽のときだけ失敗として数える
    if (!ok) {
        std::cerr << "FAIL: " << name << "\n";
        ++failures;
    }
}

/*
{
  "責務": { "make_data_root": "テスト用の UserData 親ディレクトリを作り、その設定ディレクトリを空にして返す" },
  "処理": ["一時ディレクトリ直下に専用の名前を作る", "既存なら消して作り直す", "UserData/Config を作る", "親ディレクトリのパスを返す"],
  "引数": { "name": "テストごとに区別する名前" },
  "戻り値": { "root": "UserData の親ディレクトリのパス" },
  "エラー": { "std::filesystem_error": "ディレクトリの作成または削除に失敗した場合" },
  "副作用": { "ファイルシステム": "一時ディレクトリ配下にディレクトリを作成する" }
}
*/
std::string make_data_root(const std::string& name) {
    // 一時ディレクトリ配下の専用の場所を使い、前回の残りを消す
    const std::filesystem::path root = std::filesystem::temp_directory_path() / ("kadoka_sdl_cpu_settings_test_" + name);
    std::error_code ignored;
    std::filesystem::remove_all(root, ignored);
    std::filesystem::create_directories(runtime::config_dir(root.string()));
    return root.string();
}

/*
{
  "責務": { "write_text": "テスト用の standard_cpu.json を指定内容で書く" },
  "処理": ["ファイルを新規に開く", "内容をそのまま書き込む"],
  "引数": {
    "path": "書き込むファイルのパス",
    "content": "書き込む内容"
  },
  "戻り値": {},
  "副作用": { "ファイルシステム": "指定パスのファイルを作成または上書きする" }
}
*/
void write_text(const std::string& path, const std::string& content) {
    // 内容をそのまま書く。失敗時は後段の検査で検出される
    std::ofstream out(path, std::ios::binary);
    out << content;
}

} // namespace

int main() {
    int failures = 0;
    const std::string default_json = runtime::serialize_cpu_config(runtime::default_cpu_config());

    // 1. 正常な設定ファイルは error が空で、内容が読み込まれる
    {
        const std::string root = make_data_root("valid");
        write_text(runtime::config_dir(root) + "/standard_cpu.json", default_json);
        const view::SdlCpuSettings s = view::load_sdl_cpu_settings(root);
        check(s.error.empty(), "valid file: error is empty", failures);
        check(runtime::serialize_cpu_config(s.config) == default_json, "valid file: config matches", failures);
    }

    // 2. ファイルが無いときは既定値と失敗理由を返す
    {
        const std::string root = make_data_root("missing");
        const view::SdlCpuSettings s = view::load_sdl_cpu_settings(root);
        check(!s.error.empty(), "missing file: error is set", failures);
        check(runtime::serialize_cpu_config(s.config) == default_json, "missing file: default config", failures);
    }

    // 3. JSON が不正なときは既定値と失敗理由を返す
    {
        const std::string root = make_data_root("broken");
        write_text(runtime::config_dir(root) + "/standard_cpu.json", "{ broken json");
        const view::SdlCpuSettings s = view::load_sdl_cpu_settings(root);
        check(!s.error.empty(), "broken json: error is set", failures);
        check(runtime::serialize_cpu_config(s.config) == default_json, "broken json: default config", failures);
    }

    // 4. 検証に失敗する内容（未知のキー）のときも既定値と失敗理由を返す
    {
        const std::string root = make_data_root("unknown_key");
        write_text(runtime::config_dir(root) + "/standard_cpu.json", "{\"version\":1,\"weights\":{},\"extra\":0}");
        const view::SdlCpuSettings s = view::load_sdl_cpu_settings(root);
        check(!s.error.empty(), "unknown key: error is set", failures);
        check(runtime::serialize_cpu_config(s.config) == default_json, "unknown key: default config", failures);
    }

    // 5. data_root が空でも例外を外へ出さず、既定値と失敗理由を返す
    {
        view::SdlCpuSettings s{};
        bool threw = false;
        try {
            s = view::load_sdl_cpu_settings("");
        } catch (...) {
            threw = true;
        }
        check(!threw, "empty data_root: does not throw", failures);
        check(!s.error.empty(), "empty data_root: error is set", failures);
        check(runtime::serialize_cpu_config(s.config) == default_json, "empty data_root: default config", failures);
    }

    if (failures != 0) {
        std::cerr << failures << " check(s) failed\n";
        return 1;
    }
    std::cout << "sdl_cpu_settings_test: all checks passed\n";
    return 0;
}
