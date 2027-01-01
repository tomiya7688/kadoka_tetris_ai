#pragma once

#include "kadoka/tetris/runtime/listen_options.hpp"

#include <cstdint>

namespace kadoka::tetris::runtime {

/*
{
  "責務": { "TcpStartupPlan": "TCP 受理サーバを起動するかどうかと、その設定を保持する" },
  "フィールド": {
    "start": "TCP 受理サーバを起動するか。--api-port が無い場合は false",
    "port": "待ち受けポート（start が false のときは 0）",
    "player": "JSONL 要求の既定の player（start が false のときは 0）"
  },
  "補足": ["この構造体は計画のみを表し、実際の起動は行わない"]
}
*/
struct TcpStartupPlan {
    bool start = false;
    std::uint16_t port = 0;
    int player = 0;
};

/*
{
  "責務": { "plan_tcp_startup": "ListenOptions から TCP 受理サーバの起動計画を作る（純関数）" },
  "処理": [
    "api_enabled が false なら、起動しない計画（start=false、port=0、player=0）を返す",
    "api_enabled が true なら、api_port と player を計画に写して返す",
    "api_enabled が true で api_port が 0、または player が負の場合は例外にする",
    "ソケットの作成や待ち受けは行わない"
  ],
  "引数": { "options": "parse_listen_options で得た解釈結果" },
  "戻り値": { "plan": "起動するかどうかと、有効な場合のポートと player" },
  "エラー": {
    "std::invalid_argument": "有効なのに port が 0、または player が負の場合（文言に値を含む）"
  },
  "副作用": { "なし": "状態を変更せず、I/O も行わない" },
  "補足": ["port=0 は OS 割り当ての意味で使うため、有効時の 0 は不正として扱う"]
}
*/
[[nodiscard]] TcpStartupPlan plan_tcp_startup(const ListenOptions& options);

} // namespace kadoka::tetris::runtime
