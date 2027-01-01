#include "kadoka/tetris/runtime/c_api.h"
#include "kadoka/tetris/runtime/listen_options.hpp"
#include "kadoka/tetris/runtime/tcp_server.hpp"
#include "kadoka/tetris/runtime/tcp_startup_plan.hpp"

#include <cstddef>
#include <cstdint>
#include <iostream>
#include <mutex>
#include <stdexcept>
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
        throw std::runtime_error(std::string("TCP enable switch integration test failed: ") + std::string(message));
    }
}

/*
{
  "責務": { "run_disabled_test": "--api-port が無い時、TCP 待ち受けの計画が無効になり、待ち受けを開始しないことを確かめる" },
  "処理": [
    "--api-port の無い引数列を解釈し、api_enabled が false であることを確かめる",
    "その結果から起動計画を作り、start が false、port と player が 0 であることを確かめる",
    "計画が無効な時は TcpLineServer を作らず start も呼ばないため、待ち受けが開かれないことを確かめる",
    "--player だけを指定しても、TCP 待ち受けは有効にならないことを確かめる"
  ],
  "副作用": { "なし": "ソケットを開かず、runtime も作らない" },
  "エラー": { "検査失敗": "期待と違う時は std::runtime_error を投げる" },
  "補足": ["待ち受けの有無は計画の start で決まり、start が false の時は呼び出し側が TcpLineServer::start を呼ばない"]
}
*/
void run_disabled_test() {
    const std::vector<std::vector<std::string>> argument_lists = {
        {},
        {"--frames", "10"},
        {"--player", "2"},
    };
    for (const std::vector<std::string>& args : argument_lists) {
        const ListenOptions options = parse_listen_options(args);
        require(!options.api_enabled, "--api-port が無いのに api_enabled が true になりました");

        const TcpStartupPlan plan = plan_tcp_startup(options);
        require(!plan.start, "--api-port が無いのに TCP 待ち受けの計画が有効になりました");
        require(plan.port == 0, "無効な計画の port が 0 ではありません");
        require(plan.player == 0, "無効な計画の player が 0 ではありません");
    }
}

#if defined(__linux__)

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
    // 戻り値: ファイル記述子。負なら未接続
    int fd() const noexcept {
        return fd_;
    }

  private:
    int fd_;
};

/*
{
  "責務": { "find_free_port": "127.0.0.1 の空きポートを OS に選ばせ、その番号を返す" },
  "処理": [
    "ポート0で一時的に bind し、getsockname で割り当てられた番号を得る",
    "一時ソケットは閉じて、番号だけを返す"
  ],
  "戻り値": { "port": "その時点で空いていたポート番号" },
  "エラー": { "作成・bind・getsockname の失敗": "std::runtime_error を投げる" },
  "補足": ["閉じた後に別プロセスが使う競合は起こりうるが、テストでは許容する"]
}
*/
std::uint16_t find_free_port() {
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    require(fd >= 0, "一時ソケットを作れませんでした");
    FdGuard guard(fd);

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = 0;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    require(::bind(fd, reinterpret_cast<sockaddr*>(&address), sizeof address) == 0, "一時ソケットの bind に失敗しました");

    socklen_t length = sizeof address;
    require(::getsockname(fd, reinterpret_cast<sockaddr*>(&address), &length) == 0, "getsockname に失敗しました");
    return ntohs(address.sin_port);
}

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
  "エラー": { "接続失敗": "ソケットを閉じてから -1 を返す（待ち受けが無い時も -1）" }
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

// 成功応答の固定文字列（jsonl_success_response と同じ内容）
const char* const kSuccessResponse = R"({"ok":true,"queued":true})";

/*
{
  "責務": { "run_enabled_test": "--api-port を指定した時に計画が有効になり、実ソケットで1行の要求に1行の応答が返ることを確かめる" },
  "処理": [
    "空いているポートを得て、--api-port にその番号を指定して引数を解釈する",
    "起動計画が有効で、port が指定番号と一致することを確かめる",
    "計画の port で TcpLineServer を開始し、接続して1行の要求を送る",
    "応答が成功応答と完全に一致し、sequence が1進むことを確かめる",
    "サーバを停止し、停止後は同じポートへ接続できないことを確かめる"
  ],
  "副作用": { "ソケット": "一時的に待ち受けと接続を開き、終わりに閉じる", "runtime": "1件の要求を投入する" },
  "エラー": { "検査失敗・起動失敗": "期待と違う時や start が失敗した時は std::runtime_error を投げる" },
  "補足": ["空きポートの取得と待ち受け開始の間に競合が起きた場合は、start の失敗として報告される"]
}
*/
void run_enabled_test() {
    const std::uint16_t free_port = find_free_port();
    const ListenOptions options = parse_listen_options({"--api-port", std::to_string(free_port), "--player", "0"});
    require(options.api_enabled, "--api-port を指定したのに api_enabled が false のままです");

    const TcpStartupPlan plan = plan_tcp_startup(options);
    require(plan.start, "--api-port を指定したのに TCP 待ち受けの計画が無効です");
    require(plan.port == free_port, "計画のポートが --api-port の値と一致しません");
    require(plan.player == 0, "計画の player が --player の値と一致しません");

    RuntimeOwner runtime;
    std::uint64_t next_sequence = 0;
    std::mutex runtime_mutex;
    TcpLineServer server(runtime.get(), &next_sequence, runtime_mutex);

    std::string error;
    require(server.start(plan.port, &error), "計画のポートで待ち受けを開始できませんでした: " + error);
    require(server.port() == plan.port, "待ち受けの実ポートが計画のポートと一致しません");

    {
        FdGuard guard(connect_loopback(plan.port));
        require(guard.fd() >= 0, "待ち受けのポートへ接続できませんでした");
        send_text(guard.fd(), R"({"player":0,"action":"move_left"})" "\n");
        const std::string response = read_line(guard.fd());
        require(response == kSuccessResponse, "1行の要求への応答が成功応答と一致しません");
    }

    server.stop();
    require(next_sequence == 1, "成功した要求の件数だけ sequence が進んでいません");
    FdGuard after_stop(connect_loopback(plan.port));
    require(after_stop.fd() < 0, "停止後のポートへ接続できてしまいました");
}

#endif

} // namespace

int main() {
    try {
        run_disabled_test();
#if defined(__linux__)
        run_enabled_test();
#else
        std::cout << "tcp_enable_switch_integration_test: Linux 以外のため実ソケットのテストは省略します\n";
#endif
    } catch (const std::exception& exception) {
        std::cerr << exception.what() << '\n';
        return 1;
    }
    std::cout << "tcp_enable_switch_integration_test: OK\n";
    return 0;
}
