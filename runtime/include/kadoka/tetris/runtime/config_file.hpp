#pragma once

#include <string>

namespace kadoka::tetris::runtime {

/*
{
  "責務": { "read_text_file": "指定パスのファイル内容をバイト列のまま文字列として読む（内容の解釈はしない）" },
  "処理": ["ファイルをバイナリモードで開く", "ディレクトリでないことを確認する", "全内容を文字列へ読み込む", "読込エラーがあれば例外を送出する"],
  "引数": { "path": "読み込むファイルのパス" },
  "戻り値": { "content": "ファイル全体の内容" },
  "エラー": {
    "std::runtime_error": "ファイルを開けない、ディレクトリである、または読込に失敗した場合（文言にパスを含む）"
  },
  "補足": ["旧Python版の _read_json の OSError 扱いに対応する。JSONとしての解釈は行わない"]
}
*/
[[nodiscard]] std::string read_text_file(const std::string& path);

/*
{
  "責務": { "ensure_config_file": "設定ファイルが無ければ既定内容を書き出し、有効な内容を返す" },
  "処理": ["パスの存在を確認する", "存在すれば書かずに既存内容を読んで返す", "無ければ親ディレクトリを作る", "一時ファイルへ既定内容を書く", "一時ファイルを本来のパスへ置き換える", "既定内容を返す"],
  "引数": {
    "path": "設定ファイルのパス",
    "default_text": "ファイルが無い場合に書き出す既定の内容"
  },
  "戻り値": { "content": "ファイルの内容。新規作成時は default_text、既存時は既存ファイルの内容" },
  "エラー": {
    "std::runtime_error": "存在確認、親ディレクトリ作成、書き出し、置き換えのいずれかに失敗した場合（文言にパスを含む）"
  },
  "副作用": {
    "ファイルシステム": "無い場合のみ親ディレクトリとファイルを作成する。既存ファイルは書き換えない",
    "一時ファイル": "'<path>.tmp' に書いてから置き換える。失敗時は一時ファイルを削除する"
  },
  "補足": ["旧Python版の ensure_input_config（無ければ既定を書き出す）に対応する", "置き換えは std::filesystem::rename によるため、同一ディレクトリ内での原子的な入れ替えを前提とする"]
}
*/
[[nodiscard]] std::string ensure_config_file(const std::string& path, const std::string& default_text);

}  // namespace kadoka::tetris::runtime
