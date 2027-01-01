#include "kadoka/tetris/runtime/cpu_config.hpp"
#include "kadoka/tetris/runtime/config_file.hpp"
#include "kadoka/tetris/runtime/data_paths.hpp"
#include "kadoka/tetris/runtime/input_file_loader.hpp"

#include <cassert>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

using namespace kadoka::tetris::runtime;

namespace {

// 検査に使う、有効な input.json の内容。player 0 の move_left を Left にしている。
constexpr std::string_view kValidInputJson = R"({
  "version": 1,
  "players": {
    "1": {
      "move_left": "j", "move_right": "l", "rotate_cw": "i", "rotate_ccw": "k",
      "soft_drop": "m", "hard_drop": "Enter", "hold": "h"
    },
    "0": {
      "move_left": "Left", "move_right": "right", "rotate_cw": "up", "rotate_ccw": "z",
      "soft_drop": "down", "hard_drop": "space", "hold": "c"
    }
  }
})";

/*
{
  "責務": { "ScopedTempDir": "テスト用の一時ディレクトリを作り、破棄時に中身ごと削除する（テスト用）" },
  "処理": [
    "コンストラクタで一意な名前のディレクトリを作る",
    "デストラクタで remove_all により中身ごと削除する（失敗は無視する）"
  ],
  "フィールド": {
    "path_": "作成した一時ディレクトリのパス"
  },
  "副作用": { "ファイルシステム": "作成時にディレクトリを作り、破棄時に削除する" }
}
*/
class ScopedTempDir {
  public:
    explicit ScopedTempDir(const std::string& label) {
        // 実行時刻の値を名前に含め、同じ名前のディレクトリとぶつからないようにする
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = std::filesystem::temp_directory_path() /
                ("kadoka_data_root_distribution_" + label + "_" + std::to_string(stamp));
        std::filesystem::create_directories(path_);
    }

    ~ScopedTempDir() {
        // 後始末の失敗では例外を投げず、無視する
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }

    ScopedTempDir(const ScopedTempDir&) = delete;
    ScopedTempDir& operator=(const ScopedTempDir&) = delete;

    // 作成した一時ディレクトリのパスを返す
    [[nodiscard]] const std::filesystem::path& path() const {
        return path_;
    }

  private:
    std::filesystem::path path_;
};

/*
{
  "責務": { "write_text": "指定したパスへ文字列をそのまま書き出す（テスト用）" },
  "処理": ["バイナリモードでファイルを開き、文字列を書き出す"],
  "引数": {
    "path": "書き出すファイルのパス",
    "text": "書き出す内容"
  },
  "戻り値": { "ok": "例外を投げなかった場合は無し（void）" },
  "副作用": { "ファイルシステム": "指定パスのファイルを作成または上書きする" }
}
*/
void write_text(const std::filesystem::path& path, std::string_view text) {
    std::ofstream out(path, std::ios::binary);
    out << text;
}

/*
{
  "責務": { "check_config_read_from_exe_dir": "配布の設定ディレクトリ（実行ファイルの隣の UserData/Config）から、resolve_data_root 経由で input.json と standard_cpu.json が読めることを検査する（テスト用）" },
  "処理": [
    "一時ディレクトリに、実行ファイルの隣の dist 配置と、別の作業ディレクトリを作る",
    "実行ファイルの隣の UserData/Config に input.json と standard_cpu.json を置く",
    "作業ディレクトリには設定ファイルを置かない",
    "packaged を真にして resolve_data_root が実行ファイルの隣のパスを返すことを確認する",
    "config_dir で求めた設定ディレクトリから input.json を読み、kLoaded で player 0 の割当が引けることを確認する",
    "standard_cpu.json を read_text_file で読み、parse_cpu_config の結果が既定値と一致することを確認する",
    "packaged を偽にすると作業ディレクトリが基点になり、同じ設定が見えないことを確認する"
  ],
  "引数": {},
  "戻り値": { "ok": "全ての検査が成立すれば無し（void）" },
  "副作用": { "ファイルシステム": "一時ディレクトリの中にだけファイルを作り、終了時に削除する" }
}
*/
void check_config_read_from_exe_dir() {
    ScopedTempDir sandbox("exe_dir");
    // 実行ファイルの隣（配布の配置）と、配布と無関係な作業ディレクトリを分けて作る
    const std::filesystem::path exe_dir = sandbox.path() / "KadokaTetrisAI";
    const std::filesystem::path working_dir = sandbox.path() / "elsewhere";
    std::filesystem::create_directories(exe_dir / "UserData" / "Config");
    std::filesystem::create_directories(working_dir);

    // 実行ファイルの隣の設定ディレクトリに、2 つの設定ファイルを置く
    const std::filesystem::path config_path = exe_dir / "UserData" / "Config";
    write_text(config_path / "input.json", kValidInputJson);
    write_text(config_path / "standard_cpu.json", serialize_cpu_config(default_cpu_config()));

    // 配布実行なら、実行ファイルの隣のパスが保存先の親になる
    const std::string root = resolve_data_root(std::nullopt, true, exe_dir.string(), working_dir.string());
    assert(root == exe_dir.string());
    assert(config_dir(root) == (exe_dir / "UserData" / "Config").string());

    // input.json が実ファイルから読め、player 0 の割当が引ける
    const InputFileLoadResult input_result = load_player0_key_config(config_dir(root));
    assert(input_result.status == InputFileStatus::kLoaded);
    assert(input_result.keys.has_value());
    assert(input_result.reason.empty());
    assert(action_for_config_key(*input_result.keys, "Left").has_value());

    // standard_cpu.json が実ファイルから読め、既定値と同じ内容になる
    const std::string cpu_text =
        read_text_file((std::filesystem::path(config_dir(root)) / "standard_cpu.json").string());
    const CpuConfig cpu = parse_cpu_config(cpu_text);
    assert(cpu.version == 1);
    assert(serialize_cpu_config(cpu) == serialize_cpu_config(default_cpu_config()));

    // 偽の場合は作業ディレクトリが基点になり、実行ファイルの隣の設定は見えない
    const std::string source_root = resolve_data_root(std::nullopt, false, exe_dir.string(), working_dir.string());
    assert(source_root == working_dir.string());
    const InputFileLoadResult missing_result = load_player0_key_config(config_dir(source_root));
    assert(missing_result.status == InputFileStatus::kMissing);
}

} // namespace

// {
//   責務: [main: 配布の設定ディレクトリを読む経路を検査する]
//   処理: [1: 実行ファイルの隣の UserData/Config から input.json と standard_cpu.json が読めることを確認する]
//   引数: [なし]
//   戻り値: [全assertが成立すれば0]
// }
int main() {
    check_config_read_from_exe_dir();
    return 0;
}
