#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace kadoka::tetris::runtime {

/*
{
  "責務": { "ListenOptions": "旧版と同じ意味の --api-port と --player の指定を保持する" },
  "フィールド": {
    "api_enabled": "JSONL の TCP 待ち受けを有効にするか。--api-port が無い場合は false（既定で開かない）",
    "api_port": "待ち受けポート（1 から 65535）。api_enabled が false のときは使わない",
    "player": "JSONL 要求の既定の player（0 以上）。--player が無い場合は 0"
  },
  "補足": ["port=0 は OS 割り当ての意味で使うため、無効の表現には使わず api_enabled で表す"]
}
*/
struct ListenOptions {
    bool api_enabled = false;
    std::uint16_t api_port = 0;
    int player = 0;
};

/*
{
  "責務": { "parse_listen_options": "コマンドライン引数から --api-port と --player を解釈する" },
  "処理": [
    "引数を先頭から順に見る",
    "--api-port と --player（空白区切り・=区切りの両方）を見つけたら値を取り出す",
    "値が無い、または次の引数が -- で始まる場合は例外にする",
    "ポートは 1 から 65535 の 10 進整数として検証し、有効にする",
    "player は 0 以上の 10 進整数として検証する",
    "同じオプションが複数回あれば後のものを採る",
    "それ以外の引数は他の解析部の担当として無視する"
  ],
  "引数": { "args": "プログラム名を除いたコマンドライン引数の列" },
  "戻り値": { "options": "解釈結果。--api-port が無ければ api_enabled は false" },
  "エラー": {
    "std::invalid_argument": "値が無い、10 進整数でない、範囲外である場合（文言にオプション名と値を含む）"
  },
  "補足": ["数字以外（符号、空白、接尾辞を含む）は拒否する", "旧Python版の argparse の既定挙動（後勝ち）に合わせる"]
}
*/
[[nodiscard]] ListenOptions parse_listen_options(const std::vector<std::string>& args);

} // namespace kadoka::tetris::runtime
