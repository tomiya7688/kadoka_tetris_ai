#include "kadoka/tetris/runtime/standard_cpu_loader.hpp"

#include "kadoka/tetris/runtime/config_file.hpp"
#include "kadoka/tetris/runtime/cpu_config.hpp"
#include "kadoka/tetris/runtime/data_paths.hpp"

#include <cassert>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <system_error>

using namespace kadoka::tetris::runtime;

namespace {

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
    const std::filesystem::path root = std::filesystem::temp_directory_path() / ("kadoka_loader_test_" + name);
    std::error_code ignored;
    std::filesystem::remove_all(root, ignored);
    std::filesystem::create_directories(config_dir(root.string()));
    return root.string();
}

/*
{
  "責務": { "write_file": "テスト用のファイルを指定内容で書く" },
  "処理": ["ファイルを新規に開く", "内容をそのまま書き込む"],
  "引数": {
    "path": "書き込むファイルのパス",
    "content": "書き込む内容"
  },
  "戻り値": { "ok": "戻り値なし（void）" },
  "エラー": { "std::runtime_error": "ファイルを開けない場合" },
  "副作用": { "ファイルシステム": "指定パスのファイルを作成または上書きする" }
}
*/
void write_file(const std::string& path, const std::string& content) {
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        throw std::runtime_error("テストファイルを開けません: " + path);
    }
    out << content;
}

/*
{
  "責務": { "same_weights": "2つのCPU設定の重みが全て一致するかを比べる" },
  "処理": ["6つの重みを順に比べる", "全て一致すれば真を返す"],
  "引数": {
    "left": "比較する一方のCPU設定",
    "right": "比較する他方のCPU設定"
  },
  "戻り値": { "same": "重みが全て一致すれば真" }
}
*/
bool same_weights(const CpuConfig& left, const CpuConfig& right) {
    const auto& a = left.weights;
    const auto& b = right.weights;
    return a.cleared_lines == b.cleared_lines && a.aggregate_height == b.aggregate_height &&
           a.max_height == b.max_height && a.holes == b.holes && a.covered_hole_cells == b.covered_hole_cells &&
           a.bumpiness == b.bumpiness;
}

} // namespace

// {
//   責務: [main: standard_cpu.json を設定ディレクトリから読む経路の期待値を検証する]
//   処理: [1: 既定内容の読込を確認する 2: 変更した重みの読込を確認する 3: ファイル欠落の拒否を確認する 4: 形式不正の拒否を確認する 5: 空の data_root の拒否を確認する]
//   引数: [なし]
//   戻り値: [全assertが成立すれば0]
// }
int main() {
    // 既定内容を書き出したファイルは、既定のCPU設定として読める
    {
        const std::string root = make_data_root("default");
        const std::string path = config_dir(root) + "/standard_cpu.json";
        write_file(path, serialize_cpu_config(default_cpu_config()));
        const CpuConfig loaded = load_standard_cpu_config(root);
        assert(loaded.version == 1);
        assert(same_weights(loaded, default_cpu_config()));
    }

    // 重みを変えた内容は、その値で読める（既定値へ戻らない）
    {
        const std::string root = make_data_root("custom");
        const std::string path = config_dir(root) + "/standard_cpu.json";
        write_file(path, "{\"version\":1,\"weights\":{\"cleared_lines\":1.5,\"aggregate_height\":-2,"
                         "\"max_height\":0.25,\"holes\":-7.0,\"covered_hole_cells\":3,\"bumpiness\":-0.5}}");
        const CpuConfig loaded = load_standard_cpu_config(root);
        assert(loaded.weights.cleared_lines == 1.5);
        assert(loaded.weights.aggregate_height == -2.0);
        assert(loaded.weights.max_height == 0.25);
        assert(loaded.weights.holes == -7.0);
        assert(loaded.weights.covered_hole_cells == 3.0);
        assert(loaded.weights.bumpiness == -0.5);
    }

    // standard_cpu.json が無い場合は runtime_error で拒否する（既定値を書き出さない）
    {
        const std::string root = make_data_root("missing");
        bool rejected = false;
        try {
            (void)load_standard_cpu_config(root);
        } catch (const std::runtime_error&) {
            rejected = true;
        }
        assert(rejected);
        assert(!std::filesystem::exists(config_dir(root) + "/standard_cpu.json"));
    }

    // 形式に合わない内容は std::invalid_argument で拒否する（未知のトップキー）
    {
        const std::string root = make_data_root("invalid");
        write_file(config_dir(root) + "/standard_cpu.json", "{\"version\":1,\"weights\":{},\"extra\":0}");
        bool rejected = false;
        try {
            (void)load_standard_cpu_config(root);
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        assert(rejected);
    }

    // 空の data_root は std::invalid_argument で拒否する
    {
        bool rejected = false;
        try {
            (void)load_standard_cpu_config("");
        } catch (const std::invalid_argument&) {
            rejected = true;
        }
        assert(rejected);
    }

    return 0;
}
