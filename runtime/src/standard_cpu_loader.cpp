#include "kadoka/tetris/runtime/standard_cpu_loader.hpp"

#include "kadoka/tetris/runtime/config_file.hpp"
#include "kadoka/tetris/runtime/data_paths.hpp"

#include <string_view>

namespace kadoka::tetris::runtime {

namespace {

// 設定ディレクトリ内の CPU 設定ファイル名（旧 Python 版と同じ名前）
constexpr std::string_view kStandardCpuFileName = "standard_cpu.json";

} // namespace

/*
{
  "責務": { "load_standard_cpu_config": "UserData の親ディレクトリ直下の設定ディレクトリから standard_cpu.json を読み、検証済みのCPU設定を返す" },
  "処理": [
    "config_dir で '<data_root>/UserData/Config' を組み立てる",
    "'standard_cpu.json' のパスを連結する",
    "read_text_file でファイル内容を読む",
    "parse_cpu_config で JSON の解釈と検証を行う",
    "検証済みの CpuConfig を返す"
  ],
  "引数": { "data_root": "resolve_data_root が返した UserData の親ディレクトリのパス" },
  "戻り値": { "config": "検証済みのCPU設定" },
  "エラー": {
    "std::invalid_argument": "data_root が空文字の場合、または内容が standard_cpu.json の形式に合わない場合",
    "std::runtime_error": "standard_cpu.json が無い、読めない、またはディレクトリである場合（文言にパスを含む）"
  },
  "副作用": { "ファイルシステム": "読み取りのみを行う。作成・書き換えはしない" },
  "補足": [
    "読み込みの経路だけを担い、無い場合に既定値を書き出すことはしない（既定の書き出しは別の入口で行う）",
    "パスは '/' 区切りで組み立てる"
  ]
}
*/
CpuConfig load_standard_cpu_config(const std::string& data_root) {
    // 設定ディレクトリは resolve_data_root の結果から組み立てる（空なら config_dir が拒否する）
    const std::string path = config_dir(data_root) + "/" + std::string(kStandardCpuFileName);

    // ファイルの内容を読み、形式の解釈と検証は parse_cpu_config に任せる
    const std::string content = read_text_file(path);
    return parse_cpu_config(content);
}

} // namespace kadoka::tetris::runtime
