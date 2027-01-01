#pragma once

#include "kadoka/tetris/runtime/cpu_config.hpp"

#include <string>

namespace kadoka::tetris::view {

/*
{
  "責務": { "SdlCpuSettings": "SDL 起動時の CPU 設定の読込結果を、設定値と失敗理由の組で保持する" },
  "フィールド": {
    "config": "読込に成功した設定、または失敗時の既定設定（default_cpu_config の値）",
    "error": "失敗理由の文字列。読込に成功した場合は空文字"
  },
  "副作用": { "なし": "値を保持するだけで、ファイルや外部状態には触れない" },
  "補足": ["error が空でなければ config は既定値である", "例外は外へ出さず、この構造体の error に文言として入れる"]
}
*/
struct SdlCpuSettings {
    runtime::CpuConfig config{};
    std::string error{};
};

/*
{
  "責務": { "load_sdl_cpu_settings": "data_root の standard_cpu.json を読み、失敗時は既定値と失敗理由を返す。例外は外へ出さない" },
  "処理": [
    "load_standard_cpu_config を try の中で呼び、成功なら設定と空の error を返す",
    "std::exception を捕まえたら、その what() を error に入れて既定値の設定を返す",
    "std::exception 以外の例外も捕まえ、固定の失敗理由を error に入れて既定値を返す"
  ],
  "引数": { "data_root": "resolve_data_root が返した UserData の親ディレクトリのパス" },
  "戻り値": { "settings": "読込結果。config は設定値または既定値、error は失敗理由（成功時は空）" },
  "エラー": {
    "例外": "外へは投げない。失敗はすべて settings.error に文字列で返す"
  },
  "副作用": { "ファイルシステム": "読み取りのみを行う（load_standard_cpu_config に従う）。作成・書き換えはしない" },
  "補足": ["standard_cpu.json が無い場合も失敗として扱い、既定値を書き出すことはしない"]
}
*/
[[nodiscard]] SdlCpuSettings load_sdl_cpu_settings(const std::string& data_root);

} // namespace kadoka::tetris::view
