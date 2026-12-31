#include "kadoka/tetris/runtime/data_paths.hpp"

#include <cassert>
#include <optional>
#include <stdexcept>
#include <string>

using namespace kadoka::tetris::runtime;

// {
//   責務: [main: 保存先の基点とサブディレクトリ名の期待値を検証する]
//   処理: [1: override の優先を確認する 2: packaged による基点の切替を確認する 3: 空の override の拒否を確認する 4: サブディレクトリ名を確認する]
//   引数: [なし]
//   戻り値: [全assertが成立すれば0]
// }
int main() {
    // override があれば packaged や基点の値より優先される
    assert(resolve_data_root(std::optional<std::string>("/custom/root"), true, "/opt/app/bin", "/work") ==
           "/custom/root");
    assert(resolve_data_root(std::optional<std::string>("/custom/root"), false, "/opt/app/bin", "/work") ==
           "/custom/root");

    // 末尾の区切りは重複させず取り除かれる
    assert(resolve_data_root(std::optional<std::string>("/custom/root//"), false, "/opt/app/bin", "/work") ==
           "/custom/root");

    // packaged が真なら実行ファイルの配置先、偽なら作業ディレクトリを使う
    assert(resolve_data_root(std::nullopt, true, "/opt/app/bin", "/work") == "/opt/app/bin");
    assert(resolve_data_root(std::nullopt, false, "/opt/app/bin", "/work") == "/work");

    // 空の override は std::invalid_argument で拒否する
    bool rejected = false;
    try {
        (void)resolve_data_root(std::optional<std::string>(""), false, "/opt/app/bin", "/work");
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    assert(rejected);

    // サブディレクトリ名は旧Python版の Config と Logs に合わせる
    assert(config_dir("/work") == "/work/UserData/Config");
    assert(logs_dir("/work") == "/work/UserData/Logs");

    // 末尾の区切りがあっても二重にならず、ルートでも区切りが重複しない
    assert(config_dir("/work/") == "/work/UserData/Config");
    assert(logs_dir("/") == "/UserData/Logs");

    return 0;
}
