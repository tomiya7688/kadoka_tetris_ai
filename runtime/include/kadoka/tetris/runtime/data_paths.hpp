#pragma once

#include <optional>
#include <string>

namespace kadoka::tetris::runtime {

/*
{
  "責務": { "resolve_data_root": "UserDataの親ディレクトリを決定する（ファイルシステムには触れない）" },
  "処理": ["overrideが有りなら空文字を拒否して末尾の区切りを整えた値を返す", "packagedなら実行ファイルの配置先、偽なら作業ディレクトリを基点に選ぶ", "基点が空なら拒否する", "末尾の区切りを整えて返す"],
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
  "補足": ["旧Python版のapplication_rootとensure_user_dataの --data-root 上書きに対応する", "区切りは '/' のみを使う"]
}
*/
[[nodiscard]] std::string resolve_data_root(std::optional<std::string> override_root,
                                            bool packaged,
                                            std::string executable_dir,
                                            std::string working_dir);

/*
{
  "責務": { "config_dir": "設定ディレクトリのパスを組み立てる（ファイルシステムには触れない）" },
  "処理": ["rootの末尾の区切りを整える", "'<root>/UserData/Config' を組み立てて返す"],
  "引数": { "root": "resolve_data_root が返した親ディレクトリのパス" },
  "戻り値": { "path": "'<root>/UserData/Config' の形のパス" },
  "エラー": {
    "std::invalid_argument": "rootが空文字の場合"
  },
  "補足": ["旧Python版の USER_DATA_SUBDIRECTORIES の 'Config' に対応する"]
}
*/
[[nodiscard]] std::string config_dir(const std::string& root);

/*
{
  "責務": { "logs_dir": "ログディレクトリのパスを組み立てる（ファイルシステムには触れない）" },
  "処理": ["rootの末尾の区切りを整える", "'<root>/UserData/Logs' を組み立てて返す"],
  "引数": { "root": "resolve_data_root が返した親ディレクトリのパス" },
  "戻り値": { "path": "'<root>/UserData/Logs' の形のパス" },
  "エラー": {
    "std::invalid_argument": "rootが空文字の場合"
  },
  "補足": ["旧Python版の USER_DATA_SUBDIRECTORIES の 'Logs' に対応する"]
}
*/
[[nodiscard]] std::string logs_dir(const std::string& root);

}  // namespace kadoka::tetris::runtime
