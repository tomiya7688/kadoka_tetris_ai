#include "kadoka/tetris/runtime/config_file.hpp"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <random>
#include <stdexcept>
#include <string>
#include <system_error>

using namespace kadoka::tetris::runtime;

/*
{
  "責務": { "TempDirGuard": "テスト用の一時ディレクトリを作成し、破棄時に削除する" },
  "フィールド": { "path_": "作成した一時ディレクトリのパス" },
  "処理": ["temp_directory_path配下に一意な名前のディレクトリを作る", "破棄時にディレクトリを再帰的に削除する"],
  "副作用": { "ファイルシステム": "一時ディレクトリを作成し、破棄時に削除する" },
  "補足": ["削除時のエラーは無視する（テストの判定に影響させない）"]
}
*/
class TempDirGuard {
  public:
    /*
    {
      "責務": { "TempDirGuard": "一意な名前の一時ディレクトリを作成する" },
      "処理": ["時刻と乱数を名前に含める", "temp_directory_path配下にディレクトリを作成する"],
      "引数": {},
      "戻り値": {},
      "エラー": { "std::filesystem::filesystem_error": "作成に失敗した場合" }
    }
    */
    TempDirGuard() {
        // 時刻と乱数で既存のディレクトリと衝突しない名前にする
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        const auto nonce = std::random_device{}();
        path_ = std::filesystem::temp_directory_path() /
                ("kadoka_config_file_test_" + std::to_string(stamp) + "_" + std::to_string(nonce));
        std::filesystem::create_directories(path_);
    }

    /*
    {
      "責務": { "~TempDirGuard": "一時ディレクトリを再帰的に削除する" },
      "処理": ["remove_allを呼ぶ", "削除失敗は無視する"],
      "引数": {},
      "戻り値": {},
      "副作用": { "ファイルシステム": "一時ディレクトリとその中身を削除する" }
    }
    */
    ~TempDirGuard() {
        std::error_code ec;
        std::filesystem::remove_all(path_, ec);
    }

    TempDirGuard(const TempDirGuard&) = delete;
    TempDirGuard& operator=(const TempDirGuard&) = delete;

    /*
    {
      "責務": { "path": "作成した一時ディレクトリのパスを返す" },
      "処理": ["保持しているpathを返す"],
      "引数": {},
      "戻り値": { "path": "一時ディレクトリのパス" }
    }
    */
    [[nodiscard]] const std::filesystem::path& path() const {
        return path_;
    }

  private:
    std::filesystem::path path_;
};

// {
//   責務: [main: read_text_fileとensure_config_fileの4つの振る舞いを検証する]
//   処理: [1: 既存ファイルを読む 2: 無ければ既定を書いて返す 3: 2回目は既存内容を保つ 4: 読めないパスでruntime_errorを送出する]
//   引数: [なし]
//   戻り値: [全assertが成立すれば0]
// }
int main() {
    TempDirGuard guard;
    const std::filesystem::path root = guard.path();

    // 既存ファイルは内容をそのまま読める
    const std::filesystem::path existing = root / "existing.json";
    {
        std::ofstream out(existing, std::ios::binary);
        out << "{\"version\": 1}";
    }
    assert(read_text_file(existing.string()) == "{\"version\": 1}");

    // 無ければ既定内容を書き出し、それを返す（親ディレクトリも作られる）
    const std::filesystem::path nested = root / "UserData" / "Config" / "input.json";
    const std::string default_text = "{\"version\": 1, \"players\": []}";
    assert(ensure_config_file(nested.string(), default_text) == default_text);
    assert(std::filesystem::exists(nested));
    assert(read_text_file(nested.string()) == default_text);

    // 2回目は書き換えず、既存の内容を返す
    assert(ensure_config_file(nested.string(), "{\"other\": true}") == default_text);
    assert(read_text_file(nested.string()) == default_text);

    // 存在しないパスの読込は、パスを含む std::runtime_error で拒否する
    const std::string missing = (root / "missing.json").string();
    bool rejected = false;
    try {
        (void)read_text_file(missing);
    } catch (const std::runtime_error& error) {
        rejected = std::string(error.what()).find(missing) != std::string::npos;
    }
    assert(rejected);

    return 0;
}
