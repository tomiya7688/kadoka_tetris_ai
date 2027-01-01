#include "kadoka/tetris/runtime/tcp_startup_plan.hpp"

#include <cstdint>
#include <cstdio>
#include <stdexcept>
#include <string>

using namespace kadoka::tetris::runtime;

/*
{
  "責務": { "expect": "条件が偽なら失敗を数えて表示する" },
  "処理": ["条件を確認する", "偽なら失敗件数を増やし、名前を表示する"],
  "引数": {
    "ok": "確認する条件",
    "name": "表示するテスト名",
    "failures": "失敗件数（参照で更新する）"
  },
  "戻り値": {},
  "副作用": { "標準出力": "失敗したテスト名を表示する" }
}
*/
void expect(bool ok, const std::string& name, int& failures) {
    // 条件が偽なら失敗として数える
    if (!ok) {
        ++failures;
        std::printf("FAIL: %s\n", name.c_str());
    }
}

/*
{
  "責務": { "main": "tcp_startup_plan の計画結果を検証する" },
  "処理": [
    "無効なら起動しない計画を確認する",
    "有効ならポートと player を確認する",
    "不正な有効設定が例外になることを確認する"
  ],
  "引数": {},
  "戻り値": { "status": "失敗が無ければ 0、あれば 1" }
}
*/
int main() {
    int failures = 0;

    // 無効（--api-port 無し）なら起動しない
    {
        ListenOptions options;
        TcpStartupPlan plan = plan_tcp_startup(options);
        expect(!plan.start, "disabled does not start", failures);
        expect(plan.port == 0, "disabled port is 0", failures);
        expect(plan.player == 0, "disabled player is 0", failures);
    }

    // 有効ならポートと player を返す
    {
        ListenOptions options;
        options.api_enabled = true;
        options.api_port = 8765;
        options.player = 1;
        TcpStartupPlan plan = plan_tcp_startup(options);
        expect(plan.start, "enabled starts", failures);
        expect(plan.port == 8765, "enabled port is copied", failures);
        expect(plan.player == 1, "enabled player is copied", failures);
    }

    // 有効で player 既定値 0 を返す
    {
        ListenOptions options;
        options.api_enabled = true;
        options.api_port = 65535;
        TcpStartupPlan plan = plan_tcp_startup(options);
        expect(plan.start && plan.port == 65535 && plan.player == 0, "max port with default player", failures);
    }

    // 有効で port=0 は例外
    {
        ListenOptions options;
        options.api_enabled = true;
        options.api_port = 0;
        bool thrown = false;
        try {
            (void)plan_tcp_startup(options);
        } catch (const std::invalid_argument&) {
            thrown = true;
        }
        expect(thrown, "enabled port 0 throws", failures);
    }

    // 有効で player が負は例外
    {
        ListenOptions options;
        options.api_enabled = true;
        options.api_port = 8765;
        options.player = -1;
        bool thrown = false;
        try {
            (void)plan_tcp_startup(options);
        } catch (const std::invalid_argument&) {
            thrown = true;
        }
        expect(thrown, "negative player throws", failures);
    }

    if (failures == 0) {
        std::printf("tcp_startup_plan tests passed\n");
        return 0;
    }
    std::printf("%d failure(s)\n", failures);
    return 1;
}
