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
        throw std::runtime_error(std::string("TCP multiline integration test failed: ") + std::string(message));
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
    "受信の待ち時間を5秒に設定し、応答が来ない時にテストが止まらないようにする"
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
  "責務": { "run_client": "別スレッドのクライアントとして、1接続で全要求を続けて送り、応答を要求の数だけ受け取る" },
  "処理": [
    "指定ポートへ接続する",
    "要求を改行付きで、応答を待たずに連続して送る（複数行を1接続でまとめて送る）",
    "応答を1行ずつ要求の数だけ読む",
    "失敗は result.error に書く（例外は外へ出さない）"
  ],
  "引数": {
    "port": "サーバが待ち受けている実際のポート番号",
    "requests": "送る要求行（改行を含まない）を送信順に並べた列",
    "result": "応答と失敗の説明を書く出力先"
  },
  "副作用": { "result": "応答と error を書き込む" },
  "補足": ["応答を待たずに送るため、サーバが行を順に処理して応答を返すことも同時に確かめる"]
}
*/
void run_client(std::uint16_t port, const std::vector<std::string>& requests, ClientResult& result) {
    try {
        FdGuard guard(connect_loopback(port));
        const int fd = guard.fd();
        if (fd < 0) {
            throw std::runtime_error("接続できませんでした");
        }
        std::string batch;
        for (const std::string& request : requests) {
            batch += request;
            batch += '\n';
        }
        send_text(fd, batch);
        for (std::size_t index = 0; index < requests.size(); ++index) {
            result.responses.push_back(read_line(fd));
        }
    } catch (const std::exception& exception) {
        result.error = exception.what();
    }
}

/*
{
  "責務": { "run_requests_over_socket": "実ソケットの TcpLineServer をポート0で起動し、1接続で複数行を送って応答を集め、停止後の sequence を返す" },
  "処理": [
    "TcpLineServer をポート0で開始し、実際のポートを取得する",
    "別スレッドのクライアントから要求を1接続でまとめて送り、応答を要求の数だけ受け取る",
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
  "責務": { "run_valid_multiline_test": "1接続で有効な要求を3行送り、行ごとに成功応答が3行返ることを実ソケットで確かめる" },
  "処理": [
    "有効な JSON の要求を3行（移動、回転、ハードドロップ）まとめて送る",
    "応答が3行返り、各行が {\"ok\":true,\"queued\":true} と完全に一致することを確かめる",
    "成功した件数（3）だけ sequence が進むことを確かめる"
  ],
  "エラー": { "検査失敗": "期待と違う時は std::runtime_error を投げる" }
}
*/
void run_valid_multiline_test() {
    RuntimeOwner runtime;
    std::uint64_t next_sequence = 0;
    const std::vector<std::string> requests = {
        R"({"player":0,"action":"move_left"})",
        R"({"player":0,"action":"rotate_cw"})",
        R"({"player":0,"action":"hard_drop"})",
    };
    const std::vector<std::string> responses = run_requests_over_socket(runtime.get(), requests, next_sequence);

    require(responses.size() == 3, "有効な3行に対して応答が3行返りませんでした");
    for (std::size_t index = 0; index < responses.size(); ++index) {
        require(responses[index] == kSuccessResponse, "有効な要求の応答が想定と違います");
    }
    require(next_sequence == 3, "sequence が成功した要求の件数と一致しません");
}

/*
{
  "責務": { "run_invalid_line_in_middle_test": "1接続で有効・不正・有効の行を続けて送り、不正な行の後の行にも応答が返ることを実ソケットで確かめる" },
  "処理": [
    "有効な要求、不正な JSON（not json）、有効な要求2件を1接続で送る",
    "応答が4行返り、不正な行の応答だけが {\"ok\":false で始まり、他は成功応答であることを確かめる",
    "不正な行の前後とも応答が途切れず、sequence が有効な要求の2件だけ進むことを確かめる"
  ],
  "補足": [
    "仕様（JSONL_TCP待ち受け.md と JSONL API仕様.md）では、不正な JSON は {\"ok\":false,...} を返し、接続は続ける",
    "接続を閉じる規則は行が長すぎる場合と KT_INVALID_ARGUMENT の場合だけのため、この行では閉じない"
  ],
  "エラー": { "検査失敗": "期待と違う時は std::runtime_error を投げる" }
}
*/
void run_invalid_line_in_middle_test() {
    RuntimeOwner runtime;
    std::uint64_t next_sequence = 0;
    const std::vector<std::string> requests = {
        R"({"player":0,"action":"move_left"})",
        "not json",
        R"({"player":0,"action":"rotate_cw"})",
        R"({"player":0,"action":"hard_drop"})",
    };
    const std::vector<std::string> responses = run_requests_over_socket(runtime.get(), requests, next_sequence);

    require(responses.size() == 4, "不正な行を挟んだ4行に対して応答が4行返りませんでした");
    require(responses[0] == kSuccessResponse, "不正な行の前の有効な要求が成功しませんでした");
    require(responses[1].rfind(R"({"ok":false)", 0) == 0, "不正な行にエラー応答が返りませんでした");
    require(responses[2] == kSuccessResponse, "不正な行の後の有効な要求に応答が返りませんでした");
    require(responses[3] == kSuccessResponse, "不正な行の後の最後の要求に応答が返りませんでした");
    require(next_sequence == 3, "sequence が有効な要求の件数（3）と一致しません");
}

#endif

} // namespace

int main() {
    try {
#if defined(__linux__)
        run_valid_multiline_test();
        run_invalid_line_in_middle_test();
#else
        std::cout << "tcp_multiline_integration_test: Linux 以外のため実ソケットのテストは省略します\n";
#endif
    } catch (const std::exception& exception) {
        std::cerr << exception.what() << '\n';
        return 1;
    }
    std::cout << "tcp_multiline_integration_test: OK\n";
    return 0;
}
