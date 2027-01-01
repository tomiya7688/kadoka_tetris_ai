#include "kadoka/tetris/runtime/c_api.h"
#include "kadoka/tetris/runtime/tcp_server.hpp"

#include <cerrno>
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
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

using namespace kadoka::tetris::runtime;

namespace {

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
        throw std::runtime_error(std::string("TCP server test failed: ") + std::string(message));
    }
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
    // 管理しているファイル記述子を返す
    int fd() const noexcept { return fd_; }
    ~FdGuard() {
        if (fd_ >= 0) {
            ::close(fd_);
        }
    }
    FdGuard(const FdGuard&) = delete;
    FdGuard& operator=(const FdGuard&) = delete;

  private:
    int fd_;
};

/*
{
  "責務": { "connect_loopback": "127.0.0.1 の指定ポートへ接続し、ソケットを返す" },
  "処理": ["TCP ソケットを作る", "127.0.0.1:port へ connect する"],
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
    return fd;
}

/*
{
  "責務": { "read_line": "fd から改行までを1行として読み、改行を除いて返す" },
  "処理": ["1バイトずつ recv し、LF が来るまで連結する", "LF の手前までを返す"],
  "引数": { "fd": "読み取り元の接続" },
  "戻り値": { "line": "改行を除いた1行" },
  "エラー": { "切断・エラー": "LF の前に接続が閉じた場合は std::runtime_error を投げる" }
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
            throw std::runtime_error("応答の途中で接続が閉じられました");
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
  "責務": { "run_client": "別スレッドのクライアントとして、1接続で複数の行を送り、応答を1行ずつ受け取る" },
  "処理": [
    "指定ポートへ接続する",
    "有効な要求2件と、不正な JSON 1件を順に送り、各応答を1行ずつ読む",
    "失敗は result.error に書く（例外は外へ出さない）"
  ],
  "引数": {
    "port": "サーバが待ち受けている実際のポート番号",
    "result": "応答と失敗の説明を書く出力先"
  },
  "副作用": { "result": "応答と error を書き込む" }
}
*/
void run_client(std::uint16_t port, ClientResult& result) {
    try {
        FdGuard guard(connect_loopback(port));
        const int fd = guard.fd();
        if (fd < 0) {
            throw std::runtime_error("接続できませんでした");
        }
        send_text(fd, "{\"player\":0,\"action\":\"move_left\"}\n");
        result.responses.push_back(read_line(fd));
        send_text(fd, "{\"player\":0,\"action\":\"move_right\"}\n");
        result.responses.push_back(read_line(fd));
        send_text(fd, "not json\n");
        result.responses.push_back(read_line(fd));
    } catch (const std::exception& exception) {
        result.error = exception.what();
    }
}

#endif

/*
{
  "責務": { "run_tcp_server_test": "ポート0で待ち受け、別スレッドのクライアントから行を送って応答を確かめる" },
  "処理": [
    "kt_create で runtime を作り、sequence を 0 にする",
    "TcpLineServer をポート0で開始し、実際のポートを取得する",
    "別スレッドのクライアントから3行送る",
    "応答、sequence、エラー応答を確かめてから停止する"
  ],
  "エラー": { "検査失敗": "期待と違う時は std::runtime_error を投げる" }
}
*/
void run_tcp_server_test() {
#if defined(__linux__)
    kt_runtime* runtime = nullptr;
    const std::uint64_t seed = 1;
    require(kt_create(&seed, 1, &runtime) == KT_OK && runtime != nullptr, "kt_create に失敗しました");

    // テストの終了時に必ず runtime を破棄する
    struct RuntimeOwner {
        kt_runtime* value;
        ~RuntimeOwner() { kt_destroy(value); }
    } owner{runtime};

    std::mutex runtime_mutex;
    std::uint64_t next_sequence = 0;
    TcpLineServer server(runtime, &next_sequence, runtime_mutex);

    std::string error;
    require(server.start(0, &error), "ポート0での待ち受けに失敗しました: " + error);
    const std::uint16_t port = server.port();
    require(port != 0, "OS が割り当てたポートを取得できませんでした");

    ClientResult result;
    std::thread client(run_client, port, std::ref(result));
    client.join();
    server.stop();

    require(result.error.empty(), "クライアントの失敗: " + result.error);
    require(result.responses.size() == 3, "応答の行数が3行ではありません");
    require(result.responses[0] == R"({"ok":true,"queued":true})", "1行目の応答が想定と違います");
    require(result.responses[1] == R"({"ok":true,"queued":true})", "2行目の応答が想定と違います");
    require(result.responses[2].rfind(R"({"ok":false)", 0) == 0, "不正な行にエラー応答が返りませんでした");

    // 成功した要求の2件だけ sequence が進む
    std::lock_guard<std::mutex> lock(runtime_mutex);
    require(next_sequence == 2, "sequence が成功した要求の件数と一致しません");
#else
    // Linux 以外は未対応のため、開始が失敗することだけを確かめる
    kt_runtime* runtime = nullptr;
    const std::uint64_t seed = 1;
    require(kt_create(&seed, 1, &runtime) == KT_OK && runtime != nullptr, "kt_create に失敗しました");
    struct RuntimeOwner {
        kt_runtime* value;
        ~RuntimeOwner() { kt_destroy(value); }
    } owner{runtime};
    std::mutex runtime_mutex;
    std::uint64_t next_sequence = 0;
    TcpLineServer server(runtime, &next_sequence, runtime_mutex);
    std::string error;
    require(!server.start(0, &error), "Linux 以外で待ち受けが開始されました");
#endif
}

} // namespace

int main() {
    try {
        run_tcp_server_test();
    } catch (const std::exception& exception) {
        std::cerr << exception.what() << '\n';
        return 1;
    }
    std::cout << "tcp_server_test: OK\n";
    return 0;
}
