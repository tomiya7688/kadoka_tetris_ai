#include "kadoka/tetris/runtime/c_api.h"
#include "kadoka/tetris/runtime/headless_runtime.hpp"
#include "kadoka/tetris/runtime/jsonl_dispatch.hpp"
#include "kadoka/tetris/runtime/tcp_server.hpp"
#include "kadoka/tetris/runtime/versus_autoplay.hpp"
#include "kadoka/tetris/runtime/versus_response.hpp"
#include "kadoka/tetris/search_profile.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#if defined(__linux__)
#include <arpa/inet.h>
#include <cerrno>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

using namespace kadoka::tetris;
using namespace kadoka::tetris::runtime;

namespace {

/*
{
  "責務": { "check": "条件が偽なら失敗として数え、標準エラーへ場所を出す" },
  "処理": ["条件を評価し、偽なら失敗数を1増やして表示する"],
  "引数": {
    "condition": "確認する条件",
    "label": "失敗時に表示する名前",
    "failures": "失敗数の集計先"
  },
  "戻り値": { "なし": "戻り値はない" },
  "副作用": { "failures": "失敗時に増やし、標準エラーへ出力する" },
  "エラー": { "なし": "例外を送出しない" },
  "補足": ["assert と違い NDEBUG の影響を受けない"]
}
*/
void check(bool condition, const char* label, int& failures) {
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "失敗: %s\n", label);
    }
}

/*
{
  "責務": { "is_flat_versus_response": "応答が {\"ok\":true,\"winner\":0|1|null,\"draw\":真偽値} の1行の平らな形かを確かめる" },
  "処理": [
    "改行を含まないことを確かめる",
    "先頭が ok の true で始まり、versus や ticks_used を含まないことを確かめる",
    "winner の値が 0、1、null のいずれかで、draw の値と整合することを確かめる"
  ],
  "引数": { "json": "判定する応答の文字列" },
  "戻り値": { "flat": "平らな形として正しければ true" },
  "エラー": { "なし": "例外を送出しない" },
  "補足": ["引き分けは winner が null で draw が true、勝者ありは draw が false と対応させる"]
}
*/
bool is_flat_versus_response(const std::string& json) {
    const std::string prefix = "{\"ok\":true,\"winner\":";
    if (json.find('\n') != std::string::npos || json.rfind(prefix, 0) != 0) {
        return false;
    }
    if (json.find("versus") != std::string::npos || json.find("ticks_used") != std::string::npos) {
        return false;
    }
    const std::string rest = json.substr(prefix.size());
    if (rest == "null,\"draw\":true}") {
        return true;
    }
    if (rest == "0,\"draw\":false}" || rest == "1,\"draw\":false}") {
        return true;
    }
    return false;
}

/*
{
  "責務": { "direct_response": "同じ seed・上限ピース数の対戦を run_versus_autoplay で直接走らせ、期待する応答 JSON を作る" },
  "処理": [
    "強さ Easy（要求の固定値と同じ）で run_versus_autoplay を呼ぶ",
    "勝者があれば winner の結果、無ければ draw の結果へ写す",
    "versus_response_to_json で1行にする"
  ],
  "引数": {
    "seed": "対戦の seed",
    "max_pieces": "総ピース数の上限"
  },
  "戻り値": { "json": "期待する応答 JSON の文字列" },
  "副作用": { "なし": "外部状態を変えない" },
  "エラー": { "なし": "例外を送出しない（引数は正しい前提）" },
  "補足": ["要求経路の応答を、関数の直接呼び出しの結果と一致させて固定するための基準"]
}
*/
std::string direct_response(std::uint64_t seed, int max_pieces) {
    const VersusAutoplayResult autoplay = run_versus_autoplay(seed, CpuStrength::Easy, max_pieces);
    VersusSession::MatchResult result{VersusSession::MatchStatus::draw, std::nullopt};
    if (autoplay.winner.has_value()) {
        result = VersusSession::MatchResult{VersusSession::MatchStatus::winner, autoplay.winner};
    }
    return versus_response_to_json(result);
}

/*
{
  "責務": { "test_handle_line_versus_result": "JSONL の対戦結果要求が、対戦を1局走らせて平らな応答を返すことを確認する" },
  "処理": [
    "seed 8・上限ピース 200 の要求を handle_jsonl_line へ渡し、直接の対戦の応答と完全一致することを確認する",
    "応答が平らな形（ok・winner・draw の1行）であることを確認する",
    "対戦結果要求の処理で sequence と runtime の tick が変わらないことを確認する"
  ],
  "引数": { "failures": "失敗数の集計先" },
  "戻り値": { "なし": "戻り値はない" },
  "副作用": { "failures": "失敗時に増やす" },
  "エラー": { "なし": "例外を送出しない" },
  "補足": ["seed 8 は上限ピース 200 以内で勝者が決まる（versus_draw_response_integration_test と同じ組み合わせ）"]
}
*/
void test_handle_line_versus_result(int& failures) {
    const std::vector<std::uint64_t> seeds = {11, 29};
    HeadlessRuntime runtime(seeds);
    std::uint64_t next_sequence = 4;

    const std::string line = R"({"action":"versus_result","seed":8,"max_pieces":200})";
    const std::string response = handle_jsonl_line(runtime, next_sequence, line);

    check(response == direct_response(8, 200), "対戦結果要求の応答は直接の対戦の応答と一致する", failures);
    check(is_flat_versus_response(response), "対戦結果要求の応答は平らな形", failures);
    check(next_sequence == 4, "対戦結果要求では sequence を進めない", failures);
    check(runtime.current_tick() == 0, "対戦結果要求では runtime の tick を変えない", failures);
}

/*
{
  "責務": { "test_handle_line_versus_result_draw": "上限ピース数が少なく引き分けになる要求でも、winner が null で draw が true の平らな応答になることを確認する" },
  "処理": [
    "上限ピース数 1 の要求を複数の seed で処理し、各応答が直接の対戦の応答と一致することを確認する",
    "各応答が平らな形であることを確認する"
  ],
  "引数": { "failures": "失敗数の集計先" },
  "戻り値": { "なし": "戻り値はない" },
  "副作用": { "failures": "失敗時に増やす" },
  "エラー": { "なし": "例外を送出しない" },
  "補足": ["どの seed が引き分けになるかに依存せず、引き分けか勝者ありかのどちらでも平らな形になることを確かめる"]
}
*/
void test_handle_line_versus_result_small_limit(int& failures) {
    const std::vector<std::uint64_t> seeds = {11, 29};
    for (std::uint64_t seed = 1; seed <= 5; ++seed) {
        HeadlessRuntime runtime(seeds);
        std::uint64_t next_sequence = 0;
        const std::string line = R"({"action":"versus_result","seed":)" + std::to_string(seed) +
                                 R"(,"max_pieces":1})";
        const std::string response = handle_jsonl_line(runtime, next_sequence, line);
        check(response == direct_response(seed, 1), "上限1ピースの応答は直接の対戦の応答と一致する", failures);
        check(is_flat_versus_response(response), "上限1ピースの応答は平らな形", failures);
    }
}

/*
{
  "責務": { "test_handle_line_versus_result_rejects": "不正な対戦結果要求はエラー応答になり、sequence と runtime を変えないことを確認する" },
  "処理": [
    "未知のフィールド、seed・max_pieces の欠落、seed の負数、max_pieces の0 を順に渡す",
    "各応答が ok の false で始まるエラー応答であることを確認する",
    "sequence が変わらないことを確認する"
  ],
  "引数": { "failures": "失敗数の集計先" },
  "戻り値": { "なし": "戻り値はない" },
  "副作用": { "failures": "失敗時に増やす" },
  "エラー": { "なし": "例外を送出しない" },
  "補足": ["拒否理由の文言そのものではなく、エラー応答の形と副作用の有無を固定する"]
}
*/
void test_handle_line_versus_result_rejects(int& failures) {
    const std::vector<std::string> bad_lines = {
        R"({"action":"versus_result","seed":8,"max_pieces":200,"player":0})",
        R"({"action":"versus_result","seed":8})",
        R"({"action":"versus_result","max_pieces":200})",
        R"({"action":"versus_result","seed":-1,"max_pieces":200})",
        R"({"action":"versus_result","seed":8,"max_pieces":0})",
        R"({"action":"versus_result","seed":"8","max_pieces":200})",
    };
    for (const std::string& line : bad_lines) {
        const std::vector<std::uint64_t> seeds = {11, 29};
        HeadlessRuntime runtime(seeds);
        std::uint64_t next_sequence = 9;
        const std::string response = handle_jsonl_line(runtime, next_sequence, line);
        check(response.rfind(R"({"ok":false,"error":")", 0) == 0, "不正な対戦結果要求はエラー応答", failures);
        check(next_sequence == 9, "不正な対戦結果要求は sequence を変えない", failures);
        check(runtime.current_tick() == 0, "不正な対戦結果要求は tick を変えない", failures);
    }
}

#if defined(__linux__)

/*
{
  "責務": { "RuntimeOwner": "テスト用の kt_runtime を1件作り、スコープを抜ける時に破棄する" },
  "フィールド": { "runtime_": "kt_create で作ったハンドル。破棄時に kt_destroy へ渡す" },
  "処理": ["コンストラクタで seed 1 の runtime を作る", "デストラクタで kt_destroy を呼ぶ"],
  "補足": ["コピーは禁止する。ハンドルの二重破棄を防ぐため"]
}
*/
class RuntimeOwner {
  public:
    RuntimeOwner() {
        const std::uint64_t seed = 1;
        created_ = kt_create(&seed, 1, &runtime_) == KT_OK && runtime_ != nullptr;
    }
    ~RuntimeOwner() {
        if (runtime_ != nullptr) {
            kt_destroy(runtime_);
        }
    }

    RuntimeOwner(const RuntimeOwner&) = delete;
    RuntimeOwner& operator=(const RuntimeOwner&) = delete;

    /*
    {
      "責務": { "get": "管理している runtime のハンドルを返す" },
      "戻り値": { "runtime": "kt_runtime のポインタ。所有権は RuntimeOwner が持つ" }
    }
    */
    kt_runtime* get() const noexcept {
        return runtime_;
    }

    /*
    {
      "責務": { "created": "kt_create が成功したかを返す" },
      "戻り値": { "created": "ハンドルが作れていれば true" }
    }
    */
    bool created() const noexcept {
        return created_;
    }

  private:
    kt_runtime* runtime_ = nullptr;
    bool created_ = false;
};

/*
{
  "責務": { "connect_loopback": "127.0.0.1 の指定ポートへ接続し、受信の待ち時間を5秒にしたファイル記述子を返す" },
  "処理": ["TCP ソケットを作り、127.0.0.1:port へ connect する", "SO_RCVTIMEO を5秒に設定する"],
  "引数": { "port": "接続先のポート番号" },
  "戻り値": { "fd": "接続済みのファイル記述子。失敗したら -1" },
  "エラー": { "接続失敗": "ソケットを閉じてから -1 を返す" }
}
*/
int connect_loopback(std::uint16_t port) {
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        return -1;
    }
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::connect(fd, reinterpret_cast<sockaddr*>(&address), sizeof address) != 0) {
        ::close(fd);
        return -1;
    }
    timeval timeout{};
    timeout.tv_sec = 5;
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
    return fd;
}

/*
{
  "責務": { "exchange_line": "接続へ1行を送り、改行までの応答1行を受け取る" },
  "処理": ["行の末尾に改行を付けて全体を送る", "1バイトずつ受け取り、LF が来るまで連結する"],
  "引数": {
    "fd": "接続済みのファイル記述子",
    "line": "送る要求（改行を含まない）"
  },
  "戻り値": { "response": "受け取った応答（改行を除く）。失敗時は空文字列" },
  "エラー": { "送受信の失敗": "送信に失敗した時、または LF の前に切断・タイムアウトした時は空文字列を返す" }
}
*/
std::string exchange_line(int fd, const std::string& line) {
    const std::string request = line + "\n";
    std::size_t sent_total = 0;
    while (sent_total < request.size()) {
        const ssize_t sent = ::send(fd, request.data() + sent_total, request.size() - sent_total, MSG_NOSIGNAL);
        if (sent <= 0) {
            return "";
        }
        sent_total += static_cast<std::size_t>(sent);
    }

    std::string response;
    char byte = 0;
    while (true) {
        const ssize_t received = ::recv(fd, &byte, 1, 0);
        if (received < 0 && errno == EINTR) {
            continue;
        }
        if (received <= 0) {
            return "";
        }
        if (byte == '\n') {
            return response;
        }
        response.push_back(byte);
    }
}

/*
{
  "責務": { "test_tcp_versus_result_round_trip": "TCP の接続で対戦結果要求を送ると、直接の対戦と同じ平らな応答が1行で返ることを確認する" },
  "処理": [
    "kt_runtime を作り、TcpLineServer をポート 0 で起動する",
    "127.0.0.1 へ接続し、対戦結果要求を1行送って応答を受け取る",
    "応答が直接の対戦の応答と一致し、平らな形であることを確認する",
    "同じ接続で不正な対戦結果要求を送り、エラー応答が返ることを確認する"
  ],
  "引数": { "failures": "失敗数の集計先" },
  "戻り値": { "なし": "戻り値はない" },
  "副作用": { "failures": "失敗時に増やす。ソケットと runtime は関数内で閉じる" },
  "エラー": { "なし": "例外を送出しない" },
  "補足": ["接続と待ち受けの失敗は、その時点で失敗として数えて戻る"]
}
*/
void test_tcp_versus_result_round_trip(int& failures) {
    RuntimeOwner owner;
    check(owner.created(), "kt_create が成功する", failures);
    if (!owner.created()) {
        return;
    }

    std::uint64_t next_sequence = 0;
    std::mutex runtime_mutex;
    TcpLineServer server(owner.get(), &next_sequence, runtime_mutex);
    std::string error;
    check(server.start(0, &error), "待ち受けを開始できる", failures);
    if (server.port() == 0) {
        std::fprintf(stderr, "待ち受け開始の失敗: %s\n", error.c_str());
        return;
    }

    const int fd = connect_loopback(server.port());
    check(fd >= 0, "127.0.0.1 へ接続できる", failures);
    if (fd < 0) {
        return;
    }

    const std::string response = exchange_line(fd, R"({"action":"versus_result","seed":8,"max_pieces":200})");
    check(response == direct_response(8, 200), "TCP の対戦結果要求は直接の対戦の応答と一致する", failures);
    check(is_flat_versus_response(response), "TCP の対戦結果応答は平らな形", failures);
    check(next_sequence == 0, "TCP の対戦結果要求は sequence を変えない", failures);

    const std::string rejected = exchange_line(fd, R"({"action":"versus_result","seed":8})");
    check(rejected.rfind(R"({"ok":false,"error":")", 0) == 0, "TCP の不正な対戦結果要求はエラー応答", failures);

    ::close(fd);
    server.stop();
}

#endif

} // namespace

/*
{
  "責務": { "main": "JSONL の対戦結果要求が、応答経路で平らな応答へ接続されていることを確認する" },
  "処理": [
    "handle_jsonl_line の対戦結果要求、小さい上限の要求、不正な要求を確かめる",
    "Linux では TCP の接続で1往復して応答を確かめる",
    "失敗数が0なら成功を表示して 0 を返す"
  ],
  "引数": {},
  "戻り値": { "status": "全て成功なら 0、失敗があれば 1" },
  "副作用": { "標準出力・標準エラー": "結果を表示する" },
  "エラー": { "なし": "例外は各テストの中で扱う前提" }
}
*/
int main() {
    int failures = 0;
    test_handle_line_versus_result(failures);
    test_handle_line_versus_result_small_limit(failures);
    test_handle_line_versus_result_rejects(failures);
#if defined(__linux__)
    test_tcp_versus_result_round_trip(failures);
#endif

    if (failures == 0) {
        std::printf("tcp versus response path tests passed\n");
        return 0;
    }
    std::fprintf(stderr, "tcp versus response path tests failed: %d\n", failures);
    return 1;
}
