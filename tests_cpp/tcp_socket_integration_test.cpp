#include "kadoka/tetris/runtime/c_api.h"
#include "kadoka/tetris/runtime/tcp_server.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#if defined(__linux__)
#include <arpa/inet.h>
#include <cerrno>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

using namespace kadoka::tetris::runtime;

namespace {

// 成功応答の固定文字列（jsonl_success_response と同じ内容）
const char* const kSuccessResponse = R"({"ok":true,"queued":true})";

/*
{
  "責務": { "require": "条件が偽なら、メッセージつきの例外を投げてテストを失敗させる" },
  "処理": ["condition が false なら std::runtime_error を投げる"],
  "引数": {
    "condition": "満たすべき条件",
    "message": "失敗時に表示する説明"
  },
  "エラー": { "条件の不成立": "std::runtime_error を投げる" }
}
*/
void require(bool condition, std::string_view message) {
    if (!condition) {
        throw std::runtime_error(std::string("TCP socket integration test failed: ") + std::string(message));
    }
}

/*
{
  "責務": { "RuntimeOwner": "テスト用の kt_runtime を1件作り、スコープを抜ける時に破棄する" },
  "フィールド": { "runtime_": "kt_create で作ったハンドル。破棄時に kt_destroy へ渡す" },
  "処理": [
    "コンストラクタで seed 1 の runtime を作り、失敗したら例外を投げる",
    "デストラクタで kt_destroy を呼ぶ"
  ],
  "補足": ["コピーは禁止する。ハンドルの二重破棄を防ぐため"]
}
*/
class RuntimeOwner {
  public:
    RuntimeOwner() {
        const std::uint64_t seed = 1;
        require(kt_create(&seed, 1, &runtime_) == KT_OK && runtime_ != nullptr, "kt_create に失敗しました");
    }
    ~RuntimeOwner() {
        kt_destroy(runtime_);
    }

    RuntimeOwner(const RuntimeOwner&) = delete;
    RuntimeOwner& operator=(const RuntimeOwner&) = delete;

    // 管理している runtime のハンドルを返す
    // 戻り値: kt_runtime のポインタ。所有権は RuntimeOwner が持つ
    kt_runtime* get() const noexcept {
        return runtime_;
    }

  private:
    kt_runtime* runtime_ = nullptr;
};

/*
{
  "責務": { "submit_with_capacity": "kt_submit_jsonl_line を指定の応答バッファ長で1回呼び、結果を返す" },
  "処理": [
    "行の長さと応答バッファの長さを指定して kt_submit_jsonl_line を呼ぶ",
    "戻り値の状態コードと、応答長の出力先をそのまま返す"
  ],
  "引数": {
    "runtime": "テスト用の runtime ハンドル",
    "line": "改行を除いた1行の要求",
    "next_sequence": "呼び出し側が所有する次の sequence 番号への出力先（成功時だけ1進む）",
    "capacity": "応答バッファの長さ（バイト）",
    "response": "応答を書く先頭ポインタ。capacity 以上の領域であること",
    "response_length": "応答長（NUL を除く。KT_OUT_OF_RANGE 時は必要長）の出力先"
  },
  "戻り値": { "status": "kt_submit_jsonl_line の状態コード" },
  "副作用": { "next_sequence": "成功時だけ1進む", "runtime": "成功時だけ要求が投入される" }
}
*/
int32_t submit_with_capacity(kt_runtime* runtime, std::string_view line, std::uint64_t& next_sequence,
                             std::uint32_t capacity, char* response, std::uint32_t& response_length) {
    return kt_submit_jsonl_line(runtime, line.data(), static_cast<std::uint32_t>(line.size()), &next_sequence, response,
                                capacity, &response_length);
}

#if defined(__linux__)

/*
{
  "責務": { "ClientResult": "クライアントスレッドが受け取った応答と、発生したエラーを入れる" },
  "フィールド": {
    "responses": "受け取った応答行（改行を除く）を到着順に入れる",
    "error": "クライアントで起きた失敗の説明。成功時は空"
  }
}
*/
struct ClientResult {
    std::vector<std::string> responses;
    std::string error;
};

/*
{
  "責務": { "FdGuard": "ソケットのファイル記述子を、スコープを抜ける時に閉じる" },
  "フィールド": { "fd_": "管理するファイル記述子。負なら何もしない" },
  "処理": ["デストラクタで fd_ を閉じる"]
}
*/
class FdGuard {
  public:
    explicit FdGuard(int fd) : fd_(fd) {}
    ~FdGuard() {
        if (fd_ >= 0) {
            ::close(fd_);
        }
    }

    FdGuard(const FdGuard&) = delete;
    FdGuard& operator=(const FdGuard&) = delete;

    // 管理しているファイル記述子を返す
    // 戻り値: 接続済みのファイル記述子。負なら未接続
    int fd() const noexcept {
        return fd_;
    }

  private:
    int fd_;
};

/*
{
  "責務": { "connect_loopback": "127.0.0.1 の指定ポートへ接続し、受信の待ち時間を設定したソケットを返す" },
  "処理": [
    "TCP ソケットを作る",
    "127.0.0.1:port へ connect する",
    "受信の待ち時間を5秒に設定し、応答が来ない時に テストが止まらないようにする"
  ],
  "引数": { "port": "接続先のポート番号" },
  "戻り値": { "fd": "接続済みのファイル記述子。失敗したら負の値" },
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
  "責務": { "read_line": "fd から改行までを1行として読み、改行を除いて返す" },
  "処理": ["1バイトずつ recv し、LF が来るまで連結する", "LF の手前までを返す"],
  "引数": { "fd": "読み取り元の接続" },
  "戻り値": { "line": "改行を除いた1行" },
  "エラー": { "切断・タイムアウト": "LF の前に接続が閉じた、または待ち時間を過ぎた場合は std::runtime_error を投げる" }
}
*/
std::string read_line(int fd) {
    std::string line;
    char byte = 0;
    while (true) {
        const ssize_t received = ::recv(fd, &byte, 1, 0);
        if (received < 0 && errno == EINTR) {
            continue;
        }
        if (received <= 0) {
            throw std::runtime_error("応答の途中で接続が閉じられたか、待ち時間を過ぎました");
        }
        if (byte == '\n') {
            return line;
        }
        line.push_back(byte);
    }
}

/*
{
  "責務": { "send_text": "文字列の全体を fd へ送る" },
  "処理": ["送信が全体に届くまで send を繰り返す"],
  "引数": { "fd": "送信先の接続", "text": "送る文字列（改行を含めて呼び出し側が指定する）" },
  "エラー": { "送信失敗": "送れなかった場合は std::runtime_error を投げる" }
}
*/
void send_text(int fd, const std::string& text) {
    std::size_t sent_total = 0;
    while (sent_total < text.size()) {
        const ssize_t sent = ::send(fd, text.data() + sent_total, text.size() - sent_total, MSG_NOSIGNAL);
        if (sent < 0 && errno == EINTR) {
            continue;
        }
        if (sent <= 0) {
            throw std::runtime_error("送信に失敗しました");
        }
        sent_total += static_cast<std::size_t>(sent);
    }
}

/*
{
  "責務": { "run_client": "別スレッドのクライアントとして、1接続で要求を1行ずつ送り、各応答を1行ずつ受け取る" },
  "処理": [
    "指定ポートへ接続する",
    "要求を1件ずつ送り、その応答を1行読んでから次の要求を送る",
    "失敗は result.error に書く（例外は外へ出さない）"
  ],
  "引数": {
    "port": "サーバが待ち受けている実際のポート番号",
    "requests": "送る要求行（改行を含まない）を送信順に並べた列",
    "result": "応答と失敗の説明を書く出力先"
  },
  "副作用": { "result": "応答と error を書き込む" }
}
*/
void run_client(std::uint16_t port, const std::vector<std::string>& requests, ClientResult& result) {
    try {
        FdGuard guard(connect_loopback(port));
        const int fd = guard.fd();
        if (fd < 0) {
            throw std::runtime_error("接続できませんでした");
        }
        for (const std::string& request : requests) {
            send_text(fd, request + "\n");
            result.responses.push_back(read_line(fd));
        }
    } catch (const std::exception& exception) {
        result.error = exception.what();
    }
}

/*
{
  "責務": { "run_requests_over_socket": "実ソケットの TcpLineServer をポート0で起動し、要求列を送って応答を集め、停止後の sequence を返す" },
  "処理": [
    "TcpLineServer をポート0で開始し、実際のポートを取得する",
    "別スレッドのクライアントから要求を1件ずつ送り、応答を受け取る",
    "サーバを停止してから、クライアントの失敗を確かめる",
    "応答の列を返す"
  ],
  "引数": {
    "runtime": "テスト用の runtime ハンドル",
    "requests": "送る要求行の列（改行を含まない）",
    "next_sequence": "サーバに渡す sequence。停止後の値を呼び出し側が読む"
  },
  "戻り値": { "responses": "受け取った応答行を到着順に並べた列" },
  "副作用": { "next_sequence": "成功した要求の件数だけ進む" },
  "エラー": { "起動・クライアントの失敗": "std::runtime_error を投げる" }
}
*/
std::vector<std::string> run_requests_over_socket(kt_runtime* runtime, const std::vector<std::string>& requests,
                                                  std::uint64_t& next_sequence) {
    std::mutex runtime_mutex;
    TcpLineServer server(runtime, &next_sequence, runtime_mutex);

    std::string error;
    require(server.start(0, &error), "ポート0での待ち受けに失敗しました: " + error);
    const std::uint16_t port = server.port();
    require(port != 0, "OS が割り当てたポートを取得できませんでした");

    ClientResult result;
    std::thread client(run_client, port, std::cref(requests), std::ref(result));
    client.join();
    server.stop();

    require(result.error.empty(), "クライアントの失敗: " + result.error);
    require(result.responses.size() == requests.size(), "応答の行数が要求の件数と一致しません");
    return result.responses;
}

/*
{
  "責務": { "run_success_request_test": "実ソケットで正常な要求を送り、成功応答と sequence の進みを確かめる" },
  "処理": [
    "有効な要求を3件（移動、回転、ハードドロップ）送る",
    "各応答が {\"ok\":true,\"queued\":true} と完全に一致することを確かめる",
    "成功した件数（3）だけ sequence が進むことを確かめる"
  ],
  "エラー": { "検査失敗": "期待と違う時は std::runtime_error を投げる" }
}
*/
void run_success_request_test() {
    RuntimeOwner runtime;
    std::uint64_t next_sequence = 0;
    const std::vector<std::string> requests = {
        R"({"player":0,"action":"move_left"})",
        R"({"player":0,"action":"rotate_cw"})",
        R"({"player":0,"action":"hard_drop"})",
    };
    const std::vector<std::string> responses = run_requests_over_socket(runtime.get(), requests, next_sequence);

    for (std::size_t index = 0; index < responses.size(); ++index) {
        require(responses[index] == kSuccessResponse, "成功要求の応答が想定と違います");
    }
    require(next_sequence == 3, "sequence が成功した要求の件数と一致しません");
}

/*
{
  "責務": { "run_invalid_request_test": "実ソケットで不正な要求を送り、エラー応答と sequence の据え置き、接続の継続を確かめる" },
  "処理": [
    "不正な JSON、未知の action、範囲外の player を順に送り、各応答が {\"ok\":false で始まることを確かめる",
    "その後に有効な要求を送り、同じ接続で成功応答が返ることを確かめる",
    "sequence が有効な要求の1件だけ進むことを確かめる"
  ],
  "エラー": { "検査失敗": "期待と違う時は std::runtime_error を投げる" }
}
*/
void run_invalid_request_test() {
    RuntimeOwner runtime;
    std::uint64_t next_sequence = 0;
    const std::vector<std::string> requests = {
        "not json",
        R"({"player":0,"action":"no_such_action"})",
        R"({"player":9,"action":"move_left"})",
        R"({"player":0,"action":"move_left"})",
    };
    const std::vector<std::string> responses = run_requests_over_socket(runtime.get(), requests, next_sequence);

    const std::string_view error_prefix = R"({"ok":false)";
    for (std::size_t index = 0; index + 1 < responses.size(); ++index) {
        require(responses[index].rfind(error_prefix, 0) == 0, "不正な要求にエラー応答が返りませんでした");
    }
    require(responses.back() == kSuccessResponse, "エラーの後の有効な要求が成功しませんでした");
    require(next_sequence == 1, "sequence がエラー要求の分まで進みました");
}

#endif

/*
{
  "責務": { "run_out_of_range_test": "応答バッファが小さい時に KT_OUT_OF_RANGE を返し、sequence が進まず、再試行で1回だけ投入されることを確かめる" },
  "処理": [
    "成功応答の長さ（25バイト）より小さいバッファで呼び、KT_OUT_OF_RANGE と必要長 26 を確かめ、sequence が 0 のままであることを確かめる",
    "同じ要求を必要長のバッファで呼び直し、KT_OK と sequence の1進みを確かめる",
    "エラー応答も、バッファが NUL を含む必要長に届かない時は KT_OUT_OF_RANGE で sequence を進めないことを確かめる"
  ],
  "補足": [
    "待ち受けの応答バッファは 1024 バイト固定のため、実ソケットでは KT_OUT_OF_RANGE の再試行経路に入らない。その経路は kt_submit_jsonl_line を直接呼んで確かめる",
    "同じ runtime ハンドルで呼ぶ。同時呼び出しは行わない"
  ],
  "エラー": { "検査失敗": "期待と違う時は std::runtime_error を投げる" }
}
*/
void run_out_of_range_test() {
    RuntimeOwner runtime;
    std::uint64_t next_sequence = 0;
    const std::string success_line = R"({"player":0,"action":"move_left"})";

    // 成功応答の25バイトに NUL を加えた26バイトに届かない場合、状態を変えずに必要長を返す
    std::vector<char> small(25);
    std::uint32_t response_length = 0;
    require(submit_with_capacity(runtime.get(), success_line, next_sequence, 25, small.data(), response_length) ==
                KT_OUT_OF_RANGE,
            "バッファ不足で KT_OUT_OF_RANGE が返りませんでした");
    require(response_length == 26, "KT_OUT_OF_RANGE の必要長が26ではありません");
    require(next_sequence == 0, "KT_OUT_OF_RANGE の後に sequence が進みました");

    // 必要長のバッファで呼び直すと、同じ要求が1回だけ投入される
    std::vector<char> enough(response_length);
    require(submit_with_capacity(runtime.get(), success_line, next_sequence, response_length, enough.data(),
                                 response_length) == KT_OK,
            "必要長のバッファで KT_OK が返りませんでした");
    require(std::string(enough.data(), response_length) == kSuccessResponse, "成功応答の内容が想定と違います");
    require(next_sequence == 1, "再試行の後の sequence が1件分だけ進んでいません");

    // エラー応答は、NUL を含む必要長に届かないバッファで KT_OUT_OF_RANGE を返し、sequence を進めない
    const std::string error_line = "not json";
    std::vector<char> probe(1024);
    require(submit_with_capacity(runtime.get(), error_line, next_sequence, 1024, probe.data(), response_length) ==
                KT_OK,
            "エラー応答の長さを得る呼び出しが失敗しました");
    const std::uint32_t error_length = response_length;
    std::vector<char> tight(error_length);
    require(submit_with_capacity(runtime.get(), error_line, next_sequence, error_length, tight.data(),
                                 response_length) == KT_OUT_OF_RANGE,
            "エラー応答のバッファ不足で KT_OUT_OF_RANGE が返りませんでした");
    require(next_sequence == 1, "エラー応答のバッファ不足で sequence が進みました");
}

} // namespace

int main() {
    try {
#if defined(__linux__)
        run_success_request_test();
        run_invalid_request_test();
#else
        std::cout << "tcp_socket_integration_test: Linux 以外のため実ソケットのテストは省略します\n";
#endif
        run_out_of_range_test();
    } catch (const std::exception& exception) {
        std::cerr << exception.what() << '\n';
        return 1;
    }
    std::cout << "tcp_socket_integration_test: OK\n";
    return 0;
}
