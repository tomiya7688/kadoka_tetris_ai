#include "kadoka/tetris/runtime/tcp_startup_plan.hpp"

#include <stdexcept>
#include <string>

namespace kadoka::tetris::runtime {

/*
{
  "責務": { "plan_tcp_startup": "ListenOptions から TCP 受理サーバの起動計画を作る（純関数）" },
  "処理": [
    "api_enabled が false なら、起動しない計画を返す",
    "有効なら port と player を検証し、計画に写す"
  ],
  "引数": { "options": "parse_listen_options で得た解釈結果" },
  "戻り値": { "plan": "起動計画" },
  "エラー": { "std::invalid_argument": "有効なのに port が 0、または player が負の場合" },
  "副作用": { "なし": "状態を変更せず、I/O も行わない" }
}
*/
TcpStartupPlan plan_tcp_startup(const ListenOptions& options) {
    TcpStartupPlan plan;
    // 無効なら起動しない計画を返す（既定で開かない）
    if (!options.api_enabled) {
        return plan;
    }
    // port=0 は有効時には不正（OS 割り当ては使わない）
    if (options.api_port == 0) {
        throw std::invalid_argument("--api-port が 0 です（1 から 65535 を指定してください）");
    }
    // player が負なら不正
    if (options.player < 0) {
        throw std::invalid_argument("--player が負です: " + std::to_string(options.player));
    }
    plan.start = true;
    plan.port = options.api_port;
    plan.player = options.player;
    return plan;
}

} // namespace kadoka::tetris::runtime
