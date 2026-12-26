#include "kadoka/tetris/runtime/data_paths.hpp"

#include <stdexcept>
#include <string_view>
#include <utility>

namespace kadoka::tetris::runtime {

namespace {

// UserDataの親の下に作るディレクトリ名（旧Python版と同じ名前）
constexpr std::string_view kUserDataDirectory = "UserData";
constexpr std::string_view kConfigDirectory = "Config";
constexpr std::string_view kLogsDirectory = "Logs";

/*
{
  "責務": { "strip_trailing_slashes": "パス末尾の区切りを取り除く" },
  "処理": ["末尾が '/' である限り1文字取り除く", "ただしルートの '/' 1文字は残す"],
  "引数": { "path": "整形前のパス" },
  "戻り値": { "path": "末尾の '/' を含まないパス（ルートは '/'）" },
  "補足": ["空文字はそのまま返す"]
}
*/
std::string strip_trailing_slashes(std::string path) {
    // 末尾が区切りの間は取り除く。ルートの '/' だけは残す
    while (path.size() > 1 && path.back() == '/') {
        path.pop_back();
    }
    return path;
}

/*
{
  "責務": { "join_path": "基点パスと子パスを '/' で連結する" },
  "処理": ["基点がルートなら '/' に子パスを続ける", "それ以外は基点、'/'、子パスの順に連結する"],
  "引数": {
    "base": "末尾の区切りを整え済みの基点パス",
    "child": "連結する相対パス（'/' を含んでもよい）"
  },
  "戻り値": { "path": "連結後のパス" },
  "補足": ["基点は空文字でないことを呼び出し側で保証する"]
}
*/
std::string join_path(const std::string& base, std::string_view child) {
    // ルートの場合は区切りを二重にしない
    if (base == "/") {
        return "/" + std::string(child);
    }
    return base + "/" + std::string(child);
}

/*
{
  "責務": { "require_non_empty": "パス文字列が空でないことを確認する" },
  "処理": ["空文字なら引数名を含む例外を投げる"],
  "引数": {
    "path": "確認するパス",
    "name": "エラーメッセージに出す引数名"
  },
  "戻り値": { "ok": "例外を投げなかった場合は無し（void）" },
  "エラー": {
    "std::invalid_argument": "pathが空文字の場合"
  }
}
*/
void require_non_empty(const std::string& path, std::string_view name) {
    // 空の基点からは相対パスになり保存先が不定になるため拒否する
    if (path.empty()) {
        throw std::invalid_argument(std::string(name) + " は空文字にできません");
    }
}

}  // namespace

/*
{
  "責務": { "resolve_data_root": "UserDataの親ディレクトリを決定する（ファイルシステムには触れない）" },
  "処理": ["overrideが有ればそれを検証し、末尾の区切りを整えて返す", "packagedなら executable_dir、偽なら working_dir を選ぶ", "選んだ基点を検証し、末尾の区切りを整えて返す"],
  "引数": {
    "override_root": "--data-root相当の明示指定。無ければstd::nullopt",
    "packaged": "真なら配布実行としてexecutable_dirを使い、偽ならworking_dirを使う",
    "executable_dir": "実行ファイルの配置先ディレクトリ",
    "working_dir": "現在の作業ディレクトリ"
  },
  "戻り値": { "root": "UserDataを作る親ディレクトリのパス。末尾の '/' は含まない（ルートのみ '/'）" },
  "エラー": {
    "std::invalid_argument": "overrideが空文字、または選ばれた基点が空文字の場合"
  },
  "補足": ["overrideは基点より優先する", "旧Python版のapplication_rootとensure_user_dataの --data-root 上書きに対応する"]
}
*/
std::string resolve_data_root(std::optional<std::string> override_root,
                              bool packaged,
                              std::string executable_dir,
                              std::string working_dir) {
    // 明示指定があれば基点より優先する
    if (override_root.has_value()) {
        require_non_empty(*override_root, "override_root");
        return strip_trailing_slashes(std::move(*override_root));
    }

    // 配布実行は実行ファイルの配置先、ソース実行は作業ディレクトリを基点にする
    std::string base = packaged ? std::move(executable_dir) : std::move(working_dir);
    require_non_empty(base, packaged ? "executable_dir" : "working_dir");
    return strip_trailing_slashes(std::move(base));
}

/*
{
  "責務": { "config_dir": "設定ディレクトリのパスを組み立てる（ファイルシステムには触れない）" },
  "処理": ["rootが空文字でないことを確認する", "rootの末尾の区切りを整える", "'UserData/Config' を連結して返す"],
  "引数": { "root": "resolve_data_root が返した親ディレクトリのパス" },
  "戻り値": { "path": "'<root>/UserData/Config' の形のパス" },
  "エラー": {
    "std::invalid_argument": "rootが空文字の場合"
  },
  "補足": ["旧Python版の USER_DATA_SUBDIRECTORIES の 'Config' に対応する"]
}
*/
std::string config_dir(const std::string& root) {
    // 空のrootでは相対パスになるため拒否する
    require_non_empty(root, "root");
    const std::string base = strip_trailing_slashes(root);
    // UserData配下のConfigを連結する
    return join_path(join_path(base, kUserDataDirectory), kConfigDirectory);
}

/*
{
  "責務": { "logs_dir": "ログディレクトリのパスを組み立てる（ファイルシステムには触れない）" },
  "処理": ["rootが空文字でないことを確認する", "rootの末尾の区切りを整える", "'UserData/Logs' を連結して返す"],
  "引数": { "root": "resolve_data_root が返した親ディレクトリのパス" },
  "戻り値": { "path": "'<root>/UserData/Logs' の形のパス" },
  "エラー": {
    "std::invalid_argument": "rootが空文字の場合"
  },
  "補足": ["旧Python版の USER_DATA_SUBDIRECTORIES の 'Logs' に対応する"]
}
*/
std::string logs_dir(const std::string& root) {
    // 空のrootでは相対パスになるため拒否する
    require_non_empty(root, "root");
    const std::string base = strip_trailing_slashes(root);
    // UserData配下のLogsを連結する
    return join_path(join_path(base, kUserDataDirectory), kLogsDirectory);
}

}  // namespace kadoka::tetris::runtime
