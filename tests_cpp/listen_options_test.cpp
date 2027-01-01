#include "kadoka/tetris/runtime/listen_options.hpp"

#include <cstdint>
#include <cstdio>
#include <stdexcept>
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
  "責務": { "throws_invalid": "引数の解釈が invalid_argument で拒否されることを確認するための補助" },
  "処理": ["引数を解釈する", "invalid_argument が出れば true を返す", "例外が無ければ false を返す"],
  "引数": { "args": "コマンドライン引数の列" },
  "戻り値": { "rejected": "invalid_argument で拒否されたら true" },
  "補足": ["解釈結果の確認は呼び出し側で行う"]
}
*/
bool throws_invalid(const std::vector<std::string>& args) {
    // 想定どおり invalid_argument が出たかを確認する
    try {
        (void)parse_listen_options(args);
    } catch (const std::invalid_argument&) {
        return true;
    }
    return false;
}

/*
{
  "責務": { "main": "listen_options の解釈規則を確認し、失敗件数を終了コードで返す" },
  "処理": [
    "引数なしで TCP 無効と player 0 になることを確認する",
    "--api-port の正常値と境界値を確認する",
    "不正なポートと値の欠落を確認する",
    "--player の正常値と不正値を確認する",
    "他のオプションの無視と後勝ちを確認する",
    "失敗件数が 0 なら 0、そうでなければ 1 を返す"
  ],
  "引数": {},
  "戻り値": { "exit_code": "0 は全件合格、1 は失敗あり" }
}
*/
int main() {
    int failures = 0;

    // 引数なしは TCP 無効、player は 0
    {
        const ListenOptions o = parse_listen_options({});
        expect(!o.api_enabled, "no args: api disabled", failures);
        expect(o.player == 0, "no args: player 0", failures);
    }

    // --api-port の正常値と境界値
    {
        const ListenOptions o = parse_listen_options({"--api-port", "8080"});
        expect(o.api_enabled && o.api_port == 8080, "api-port 8080", failures);
        const ListenOptions lo = parse_listen_options({"--api-port", "1"});
        expect(lo.api_enabled && lo.api_port == 1, "api-port 1", failures);
        const ListenOptions hi = parse_listen_options({"--api-port", "65535"});
        expect(hi.api_enabled && hi.api_port == 65535, "api-port 65535", failures);
        const ListenOptions eq = parse_listen_options({"--api-port=9000"});
        expect(eq.api_enabled && eq.api_port == 9000, "api-port=9000", failures);
        const ListenOptions zeros = parse_listen_options({"--api-port", "0000008080"});
        expect(zeros.api_enabled && zeros.api_port == 8080, "api-port leading zeros", failures);
    }

    // 不正なポートは拒否する
    expect(throws_invalid({"--api-port", "0"}), "api-port 0 rejected", failures);
    expect(throws_invalid({"--api-port", "65536"}), "api-port 65536 rejected", failures);
    expect(throws_invalid({"--api-port", "-1"}), "api-port -1 rejected", failures);
    expect(throws_invalid({"--api-port", "+80"}), "api-port +80 rejected", failures);
    expect(throws_invalid({"--api-port", " 80"}), "api-port space rejected", failures);
    expect(throws_invalid({"--api-port", "80x"}), "api-port suffix rejected", failures);
    expect(throws_invalid({"--api-port", ""}), "api-port empty rejected", failures);
    expect(throws_invalid({"--api-port", "abc"}), "api-port abc rejected", failures);
    expect(throws_invalid({"--api-port", "99999999999999999999"}), "api-port overflow rejected", failures);
    expect(throws_invalid({"--api-port"}), "api-port missing value rejected", failures);
    expect(throws_invalid({"--api-port", "--player", "1"}), "api-port followed by option rejected", failures);
    expect(throws_invalid({"--api-port="}), "api-port= empty rejected", failures);

    // --player の正常値と不正値
    {
        const ListenOptions o = parse_listen_options({"--player", "0"});
        expect(!o.api_enabled && o.player == 0, "player 0", failures);
        const ListenOptions p = parse_listen_options({"--player", "3"});
        expect(p.player == 3, "player 3", failures);
        const ListenOptions eq = parse_listen_options({"--player=7"});
        expect(eq.player == 7, "player=7", failures);
    }
    expect(throws_invalid({"--player", "-1"}), "player -1 rejected", failures);
    expect(throws_invalid({"--player", "x"}), "player x rejected", failures);
    expect(throws_invalid({"--player"}), "player missing value rejected", failures);
    expect(throws_invalid({"--player", "3000000000"}), "player beyond int rejected", failures);

    // 他のオプションは無視し、同じオプションは後勝ちにする
    {
        const ListenOptions o = parse_listen_options({"--frames", "10", "--cpu", "--api-port", "9000"});
        expect(o.api_enabled && o.api_port == 9000, "unknown options ignored", failures);
        const ListenOptions last = parse_listen_options({"--api-port", "1000", "--api-port", "2000"});
        expect(last.api_port == 2000, "last api-port wins", failures);
        const ListenOptions pl = parse_listen_options({"--player", "1", "--player", "2"});
        expect(pl.player == 2, "last player wins", failures);
    }

    if (failures == 0) {
        std::printf("listen_options_test: all passed\n");
        return 0;
    }
    std::printf("listen_options_test: %d failure(s)\n", failures);
    return 1;
}
