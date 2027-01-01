#include "sdl_cpu_settings.hpp"

#include "kadoka/tetris/runtime/cpu_config.hpp"
#include "kadoka/tetris/runtime/standard_cpu_loader.hpp"

#include <exception>

namespace kadoka::tetris::view {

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
SdlCpuSettings load_sdl_cpu_settings(const std::string& data_root) {
    SdlCpuSettings settings{};
    try {
        // 読込と検証は標準の入口に任せ、成功時はそのまま結果に入れる
        settings.config = runtime::load_standard_cpu_config(data_root);
    } catch (const std::exception& e) {
        // 失敗時は既定値に戻し、理由の文言を呼び出し側へ渡す
        settings.config = runtime::default_cpu_config();
        settings.error = e.what();
    } catch (...) {
        // 想定外の例外も外へ出さず、固定の文言で失敗を伝える
        settings.config = runtime::default_cpu_config();
        settings.error = "unknown error while loading standard_cpu.json";
    }
    return settings;
}

} // namespace kadoka::tetris::view
