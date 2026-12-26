#include "kadoka/tetris/runtime/input_file_loader.hpp"

#include "kadoka/tetris/runtime/input_bindings.hpp"

#include <chrono>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>

using namespace kadoka::tetris::runtime;

// 失敗件数。0 のままなら全テストが通ったことになる。
namespace {
int g_failures = 0;
}

/*
{
  "責務": { "expect": "条件を検査し、偽なら失敗として表示する（テスト用）" },
  "処理": ["条件が偽なら失敗件数を増やし、名前を標準エラーへ出す"],
  "引数": {
    "condition": "真であるべき条件",
    "name": "検査の名前"
  },
  "戻り値": [],
  "副作用": { "g_failures": "失敗時に1増やす" }
}
*/
void expect(bool condition, std::string_view name) {
    if (!condition) {
        ++g_failures;
        std::fprintf(stderr, "FAILED: %.*s\n", static_cast<int>(name.size()), name.data());
    }
}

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
  "副作用": { "ファイルシステム": "作成時にディレクトリを作り、破棄時に削除する" },
  "補足": ["テストの途中で失敗しても、スコープを抜ける時に後始末される"]
}
*/
class ScopedTempDir {
  public:
    explicit ScopedTempDir(const std::string& label) {
        // 実行時刻の値を名前に含め、同じ名前のディレクトリとぶつからないようにする
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        path_ = std::filesystem::temp_directory_path() /
                ("kadoka_input_file_loader_" + label + "_" + std::to_string(stamp));
        std::filesystem::create_directories(path_);
    }

    ~ScopedTempDir() {
        // 後始末の失敗では例外を投げず、無視する
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }

    ScopedTempDir(const ScopedTempDir&) = delete;
    ScopedTempDir& operator=(const ScopedTempDir&) = delete;

    /*
    {
      "責務": { "path": "一時ディレクトリのパスを返す" },
      "引数": {},
      "戻り値": { "path": "作成した一時ディレクトリのパス" }
    }
    */
    const std::filesystem::path& path() const {
        return path_;
    }

  private:
    std::filesystem::path path_;
};

/*
{
  "責務": { "write_text": "指定したパスへ文字列をそのまま書き出す（テスト用）" },
  "処理": ["バイナリモードでファイルを開き、文字列を書き込む"],
  "引数": {
    "path": "書き出すファイルのパス",
    "text": "書き出す内容"
  },
  "戻り値": [],
  "副作用": { "ファイル": "同名のファイルがあれば上書きする" }
}
*/
void write_text(const std::filesystem::path& path, std::string_view text) {
    std::ofstream out(path, std::ios::binary);
    out << text;
}

// 検査に使う、両プレイヤー分を含む有効な input.json の内容。player 0 の move_left を Left、hold を c にしている。
constexpr std::string_view kValidJson = R"({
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
  "責務": { "check_valid_file_loads": "正しい input.json が割当として読み込まれることを検査する（テスト用）" },
  "処理": [
    "有効な input.json を一時ディレクトリに置いて読み込む",
    "結果が kLoaded で、割当があり、理由が空であることを確認する",
    "player 0 の割当から、キー名に対応する操作が引けることを確認する"
  ],
  "引数": {},
  "戻り値": []
}
*/
void check_valid_file_loads() {
    ScopedTempDir dir("valid");
    write_text(dir.path() / "input.json", kValidJson);

    const InputFileLoadResult result = load_player0_key_config(dir.path().string());
    expect(result.status == InputFileStatus::kLoaded, "valid input.json is loaded");
    expect(result.keys.has_value(), "valid input.json gives a player 0 binding");
    expect(result.reason.empty(), "loaded result has no reason");
    if (!result.keys.has_value()) {
        return;
    }
    expect(result.keys->key_names[static_cast<std::size_t>(SemanticAction::MoveLeft)] == "Left",
           "loaded player 0 move_left is Left");
    expect(action_for_config_key(*result.keys, "left") == SemanticAction::MoveLeft,
           "action_for_config_key maps left to move_left");
    expect(action_for_config_key(*result.keys, " LEFT ") == SemanticAction::MoveLeft,
           "action_for_config_key ignores case and surrounding spaces");
    expect(action_for_config_key(*result.keys, "c") == SemanticAction::Hold, "action_for_config_key maps c to hold");
    expect(!action_for_config_key(*result.keys, "x").has_value(), "unbound key gives no action");
    expect(!action_for_config_key(*result.keys, "   ").has_value(), "blank key name gives no action");
}

/*
{
  "責務": { "check_missing_file": "input.json が無い時に kMissing になることを検査する（テスト用）" },
  "処理": [
    "input.json を置かない一時ディレクトリを読み込む",
    "結果が kMissing で、割当と理由が空であることを確認する"
  ],
  "引数": {},
  "戻り値": []
}
*/
void check_missing_file() {
    ScopedTempDir dir("missing");

    const InputFileLoadResult result = load_player0_key_config(dir.path().string());
    expect(result.status == InputFileStatus::kMissing, "missing input.json is reported as missing");
    expect(!result.keys.has_value(), "missing input.json gives no binding");
    expect(result.reason.empty(), "missing input.json gives no reason");
}

/*
{
  "責務": { "check_invalid_json_fails": "不正な JSON が kFailed になり、理由が空でないことを検査する（テスト用）" },
  "処理": [
    "閉じていない JSON を input.json として置き、読み込む",
    "結果が kFailed で、割当が無く、理由が空でないことを確認する"
  ],
  "引数": {},
  "戻り値": []
}
*/
void check_invalid_json_fails() {
    ScopedTempDir dir("invalid");
    write_text(dir.path() / "input.json", "{");

    const InputFileLoadResult result = load_player0_key_config(dir.path().string());
    expect(result.status == InputFileStatus::kFailed, "invalid JSON is reported as failed");
    expect(!result.keys.has_value(), "invalid JSON gives no binding");
    expect(!result.reason.empty(), "invalid JSON gives a non-empty reason");
}

/*
{
  "責務": { "check_directory_fails": "input.json がディレクトリの時に kFailed になることを検査する（テスト用）" },
  "処理": [
    "input.json という名前のディレクトリを作って読み込む",
    "結果が kFailed で、割当が無く、理由が空でないことを確認する"
  ],
  "引数": {},
  "戻り値": []
}
*/
void check_directory_fails() {
    ScopedTempDir dir("directory");
    std::filesystem::create_directories(dir.path() / "input.json");

    const InputFileLoadResult result = load_player0_key_config(dir.path().string());
    expect(result.status == InputFileStatus::kFailed, "input.json as a directory is reported as failed");
    expect(!result.keys.has_value(), "input.json as a directory gives no binding");
    expect(!result.reason.empty(), "input.json as a directory gives a non-empty reason");
}

/*
{
  "責務": { "check_empty_dir_fails": "設定ディレクトリが空文字の時に kFailed になることを検査する（テスト用）" },
  "処理": ["空の設定ディレクトリを渡し、kFailed で理由が空でないことを確認する"],
  "引数": {},
  "戻り値": []
}
*/
void check_empty_dir_fails() {
    const InputFileLoadResult result = load_player0_key_config(std::string_view{});
    expect(result.status == InputFileStatus::kFailed, "empty config dir is reported as failed");
    expect(!result.reason.empty(), "empty config dir gives a non-empty reason");
}

/*
{
  "責務": { "check_bom_prefixed_file_fails": "先頭に UTF-8 BOM（EF BB BF）が付いた input.json が kFailed になることを検査する（テスト用）" },
  "処理": [
    "有効な JSON の先頭に UTF-8 BOM を付けて input.json として置き、読み込む",
    "結果が kFailed で、割当が無く、理由が空でないことを確認する"
  ],
  "引数": {},
  "戻り値": [],
  "補足": [
    "実装は BOM を読み飛ばさない（json_min.cpp の skip_whitespace は空白・タブ・改行・復帰だけを飛ばす）ため、先頭の BOM は文法違いとして拒否される",
    "BOM を許容する仕様へ変える場合は、この期待値と実装を同時に変える"
  ]
}
*/
void check_bom_prefixed_file_fails() {
    ScopedTempDir dir("bom");
    // UTF-8 の BOM（EF BB BF）を先頭に付けた有効な JSON を作る
    const std::string bom_json = std::string("\xEF\xBB\xBF") + std::string(kValidJson);
    write_text(dir.path() / "input.json", bom_json);

    const InputFileLoadResult result = load_player0_key_config(dir.path().string());
    expect(result.status == InputFileStatus::kFailed, "input.json with UTF-8 BOM is reported as failed");
    expect(!result.keys.has_value(), "input.json with UTF-8 BOM gives no binding");
    expect(!result.reason.empty(), "input.json with UTF-8 BOM gives a non-empty reason");
}

// {
//   責務: [main: input.json の読込結果（割当・無し・失敗）と、キー名から操作への変換を検査する]
//   処理: [1: 有効なファイルの読込を検査する 2: 無いファイルを検査する 3: 不正な JSON を検査する 4: ディレクトリを検査する 5: 空の設定ディレクトリを検査する 6: BOM 付きファイルが拒否されることを検査する]
//   引数: []
//   戻り値: [全検査が通れば0、失敗が1件でもあれば1]
// }
int main() {
    check_valid_file_loads();
    check_missing_file();
    check_invalid_json_fails();
    check_directory_fails();
    check_empty_dir_fails();
    check_bom_prefixed_file_fails();
    if (g_failures != 0) {
        std::fprintf(stderr, "input_file_loader tests failed: %d\n", g_failures);
        return 1;
    }
    std::puts("input_file_loader tests passed");
    return 0;
}
