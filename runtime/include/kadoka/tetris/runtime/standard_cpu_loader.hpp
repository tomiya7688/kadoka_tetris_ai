#pragma once

#include "kadoka/tetris/runtime/cpu_config.hpp"

#include <string>

namespace kadoka::tetris::runtime {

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
    "std::invalid_argument": "data_root が空文字の場合（config_dir から伝播）、または内容が standard_cpu.json の形式に合わない場合（parse_cpu_config から伝播）",
    "std::runtime_error": "standard_cpu.json が無い、読めない、またはディレクトリである場合（read_text_file から伝播、文言にパスを含む）"
  },
  "副作用": { "ファイルシステム": "読み取りのみを行う。作成・書き換えはしない" },
  "補足": [
    "読み込みの経路だけを担い、無い場合に既定値を書き出すことはしない（既定の書き出しは別の入口で行う）",
    "パスは '/' 区切りで組み立てる"
  ]
}
*/
[[nodiscard]] CpuConfig load_standard_cpu_config(const std::string& data_root);

} // namespace kadoka::tetris::runtime
