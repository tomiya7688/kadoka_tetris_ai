#include "kadoka/tetris/runtime/c_api.h"
#include "kadoka/tetris/runtime/tcp_server.hpp"

#include <cstddef>
#include <cstdint>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>

#if defined(__linux__)
#include <cerrno>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#endif

using namespace kadoka::tetris::runtime;

namespace {

// 成功応答の固定文字列（jsonl_success_response と同じ内容）
const char* const kSuccessResponse = R"({"ok":true,"queued":true})";

// 上限（4096 バイト）を1バイト超える行の長さ（改行を除く）
constexpr std::size_t kOversizeLineBytes = 4097;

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
        throw std::runtime_error(std::string("TCP line-too-long integration test failed: ") + std::string(message));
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
  "責務": { "read_until_close": "サーバが接続を閉じるまで受信を続け、受け取った全バイトを返す" },
  "処理": [
    "recv を繰り返し、0（相手の終了）を受けたら読み取りを終える",
    "待ち時間の超過やエラーは、接続が閉じられなかったこととして扱う"
  ],
  "引数": { "fd": "読み取り元の接続" },
  "戻り値": { "data": "サーバが閉じるまでに送られた全バイト（改行を含む）" },
  "エラー": {
    "待ち時間の超過・リセット": "接続が正常に閉じられなかったとして std::runtime_error を投げる",
    "補足": "サーバが未読の入力を残して閉じると RST になり、応答が失われうるため、正常終了（FIN）を確かめる"
  }
}
*/
std::string read_until_close(int fd) {
    std::string data;
    char chunk[512];
    while (true) {
        const ssize_t received = ::recv(fd, chunk, sizeof chunk, 0);
        if (received < 0 && errno == EINTR) {
            continue;
        }
        if (received < 0) {
            throw std::runtime_error("接続が正常に閉じられませんでした（待ち時間の超過またはリセット）");
        }
        if (received == 0) {
            return data;
        }
        data.append(chunk, static_cast<std::size_t>(received));
    }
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
  "責務": { "send_valid_request": "新しい接続で有効な要求を1件送り、応答の1行を返す" },
  "処理": [
    "指定ポートへ接続し、移動の要求を1行送る",
    "応答の1行を読み、接続を閉じる"
  ],
  "引数": { "port": "サーバが待ち受けている実際のポート番号" },
  "戻り値": { "response": "サーバが返した応答行（改行を除く）" },
  "エラー": { "接続・送受信の失敗": "std::runtime_error を投げる" }
}
*/
std::string send_valid_request(std::uint16_t port) {
    FdGuard guard(connect_loopback(port));
    require(guard.fd() >= 0, "後続の接続ができませんでした");
    send_text(guard.fd(), std::string(R"({"player":0,"action":"move_left"})") + "\n");
    return read_line(guard.fd());
}

/*
{
  "責務": { "run_line_too_long_test": "実ソケットで4097バイトの1行を送り、エラー応答の後に接続が閉じられ、ランタイムが続くことを確かめる" },
  "処理": [
    "上限を1バイト超える1行（改行を除く4097バイト）を組み立てる",
    "TcpLineServer をポート0で起動し、その行と改行を1回の送信で送る",
    "サーバが閉じるまで受信し、応答が1行の {\"ok\":false で始まる JSON であり、その後に何も続かないことを確かめる",
    "サーバを停止してから、sequence が進んでいないことを確かめる",
    "別の接続で有効な要求が成功し、sequence が1件分だけ進むことを確かめる（ランタイムが落ちていないこと）"
  ],
  "補足": [
    "JSONL_TCP待ち受け.md の「1 行の上限」の節に従い、超過した行は破棄し、エラー応答を返して接続を閉じる",
    "エラー応答の文言（line too long）は仕様書に定められていないため、ここでは固定せず {\"ok\":false で始まることだけを確かめる",
    "行の内容は解析されないため、長さだけで拒否される（JSON としての正しさは問わない）"
  ],
  "エラー": { "検査失敗": "期待と違う時は std::runtime_error を投げる" }
}
*/
void run_line_too_long_test() {
    RuntimeOwner runtime;
    std::uint64_t next_sequence = 0;
    std::mutex runtime_mutex;
    TcpLineServer server(runtime.get(), &next_sequence, runtime_mutex);

    std::string error;
    require(server.start(0, &error), "ポート0での待ち受けに失敗しました: " + error);
    const std::uint16_t port = server.port();
    require(port != 0, "OS が割り当てたポートを取得できませんでした");

    // 改行を除いて4097バイトの行。JSON の前置きに、長さを超えさせるための詰め物を足す
    const std::string prefix = R"({"player":0,"action":"move_left","pad":")";
    const std::string suffix = R"("})";
    require(prefix.size() + suffix.size() < kOversizeLineBytes, "テスト行の前置きが長すぎます");
    const std::string oversize_line =
        prefix + std::string(kOversizeLineBytes - prefix.size() - suffix.size(), 'x') + suffix;
    require(oversize_line.size() == kOversizeLineBytes, "テスト行の長さが4097バイトではありません");

    // 行と改行を1回の送信で送り、サーバが閉じるまで受信する
    std::string received;
    {
        FdGuard guard(connect_loopback(port));
        require(guard.fd() >= 0, "接続できませんでした");
        send_text(guard.fd(), oversize_line + "\n");
        received = read_until_close(guard.fd());
    }

    // 応答は改行で終わる1行だけで、{"ok":false で始まる JSON であること
    const std::string_view error_prefix = R"({"ok":false)";
    require(!received.empty() && received.back() == '\n', "エラー応答が改行で終わっていません");
    require(received.find('\n') == received.size() - 1, "エラー応答が1行ではありません");
    const std::string_view response = std::string_view(received).substr(0, received.size() - 1);
    require(response.rfind(error_prefix, 0) == 0, "超過した行にエラー応答が返りませんでした");
    require(response.back() == '}', "エラー応答が JSON の形ではありません");

    // 超過した行は破棄されるため、sequence は進まない
    require(next_sequence == 0, "超過した行で sequence が進みました");

    // ランタイムが落ちていないことを、別の接続の有効な要求で確かめる
    require(send_valid_request(port) == kSuccessResponse, "超過の後の有効な要求が成功しませんでした");
    server.stop();
    require(next_sequence == 1, "超過の後の有効な要求で sequence が1件分進みませんでした");
}

#endif

} // namespace

int main() {
    try {
#if defined(__linux__)
        run_line_too_long_test();
#else
        std::cout << "tcp_line_too_long_integration_test: Linux 以外のため実ソケットのテストは省略します\n";
#endif
    } catch (const std::exception& exception) {
        std::cerr << exception.what() << '\n';
        return 1;
    }
    std::cout << "tcp_line_too_long_integration_test: OK\n";
    return 0;
}
