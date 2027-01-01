#include "kadoka/tetris/runtime/listen_options.hpp"
#include "kadoka/tetris/runtime/tcp_startup_plan.hpp"

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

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
  "責務": { "startup_from_args": "引数を parse_listen_options で解釈し、その結果から plan_tcp_startup の計画を得る" },
  "処理": [
    "parse_listen_options で ListenOptions を作る（S54 の経路）",
    "得た ListenOptions を plan_tcp_startup に渡す（S69 の経路）",
    "計画を返す"
  ],
  "引数": { "args": "プログラム名を除いたコマンドライン引数の列" },
  "戻り値": { "plan": "plan_tcp_startup が返す起動計画" },
  "エラー": { "std::invalid_argument": "parse_listen_options または plan_tcp_startup が例外を投げた場合はそのまま伝える" },
  "副作用": { "なし": "状態を変更せず、I/O も行わない" }
}
*/
TcpStartupPlan startup_from_args(const std::vector<std::string>& args) {
    // 引数解釈の結果をそのまま起動計画へ渡す
    const ListenOptions options = parse_listen_options(args);
    return plan_tcp_startup(options);
}

/*
{
  "責務": { "main": "--api-port の有無で TCP 起動計画が変わることを統合的に固定する" },
  "処理": [
    "--api-port 無し（引数なし、他のオプションのみ）では起動しない計画になることを確認する",
    "--api-port 有り（空白区切り・=区切り）では起動し、ポートと player が写ることを確認する",
    "失敗件数が 0 なら成功として終了する"
  ],
  "引数": {},
  "戻り値": { "status": "失敗が無ければ 0、あれば 1" }
}
*/
int main() {
    int failures = 0;

    // 引数なしなら起動しない
    {
        const TcpStartupPlan plan = startup_from_args({});
        expect(!plan.start, "no args does not start", failures);
        expect(plan.port == 0, "no args port is 0", failures);
        expect(plan.player == 0, "no args player is 0", failures);
    }

    // --api-port 無しの他オプションのみでも起動しない
    {
        const TcpStartupPlan plan = startup_from_args({"--frames", "10", "--cpu", "--player", "2"});
        expect(!plan.start, "without api-port does not start", failures);
        expect(plan.port == 0, "without api-port port is 0", failures);
        expect(plan.player == 0, "without api-port player is 0", failures);
    }

    // --api-port 有り（空白区切り）なら起動する
    {
        const TcpStartupPlan plan = startup_from_args({"--api-port", "8765"});
        expect(plan.start, "api-port separated starts", failures);
        expect(plan.port == 8765, "api-port separated port is 8765", failures);
        expect(plan.player == 0, "api-port separated default player is 0", failures);
    }

    // --api-port 有り（=区切り）と --player なら起動し、player が写る
    {
        const TcpStartupPlan plan = startup_from_args({"--api-port=9000", "--player", "2"});
        expect(plan.start, "api-port equals starts", failures);
        expect(plan.port == 9000, "api-port equals port is 9000", failures);
        expect(plan.player == 2, "api-port equals player is 2", failures);
    }

    if (failures == 0) {
        std::printf("tcp_startup_disabled_integration_test: all passed\n");
        return 0;
    }
    std::printf("tcp_startup_disabled_integration_test: %d failure(s)\n", failures);
    return 1;
}
