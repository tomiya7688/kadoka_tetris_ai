#include "kadoka/tetris/runtime/tcp_server.hpp"

#include <cstddef>
#include <cstring>
#include <iostream>
#include <string>

#if defined(__linux__) || defined(_WIN32)
#include "kadoka/tetris/runtime/jsonl_framing.hpp"

#include <array>
#include <cerrno>
#include <chrono>
#include <system_error>
#include <thread>
#include <vector>
#endif

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
// winsock2.h は windows.h より先に読む
#include <winsock2.h>
#include <ws2tcpip.h>
#elif defined(__linux__)
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <unistd.h>
#endif

namespace kadoka::tetris::runtime {

namespace {

#if defined(__linux__) || defined(_WIN32)

// listen の待ち行列の長さ。接続は1件ずつ処理するため小さくてよい
constexpr int kListenBacklog = 16;
// 応答バッファの初期容量（NUL を含む）。成功応答は25バイトなので26以上あれば足りる
constexpr std::uint32_t kInitialResponseCapacity = 1024;
// 応答バッファ不足で再試行する最大回数
constexpr int kMaxSubmitAttempts = 2;
// 1回の recv で受け取る最大バイト数
constexpr std::size_t kReceiveChunkBytes = 4096;
// accept が上限（ファイル記述子の不足など）で失敗した時の待ち時間
constexpr auto kAcceptRetryDelay = std::chrono::milliseconds(10);
// 行が上限を超えた時に返すエラー応答（改行は含まない）
constexpr std::string_view kLineTooLongResponse = R"({"ok":false,"error":"line too long"})";
// 内部エラー時に返す応答（改行は含まない）
constexpr std::string_view kInternalErrorResponse = R"({"ok":false,"error":"internal error"})";

/*
{
  "責務": { "last_socket_error": "直前のソケット操作の失敗の理由を表すコードを返す" },
  "処理": ["Linux は errno を返す", "Windows は WSAGetLastError の値を返す"],
  "戻り値": { "error_code": "失敗の理由を表すコード" }
}
*/
int last_socket_error() {
#if defined(_WIN32)
    return WSAGetLastError();
#else
    return errno;
#endif
}

/*
{
  "責務": { "is_interrupted": "失敗の理由が割り込み（EINTR 相当）かを判定する" },
  "処理": ["Linux は EINTR と比べ、Windows は WSAEINTR と比べる"],
  "引数": { "error_code": "last_socket_error が返したコード" },
  "戻り値": { "interrupted": "割り込みなら true（再試行する）" }
}
*/
bool is_interrupted(int error_code) {
#if defined(_WIN32)
    return error_code == WSAEINTR;
#else
    return error_code == EINTR;
#endif
}

/*
{
  "責務": { "set_system_error": "システムの失敗の理由を、処理名と失敗の説明つきの文字列にして error へ書く" },
  "処理": ["error が NULL なら何もしない", "処理名と失敗の説明を連結して書く（Linux は strerror、Windows は system_category の説明）"],
  "引数": {
    "error": "失敗の理由を書く出力先。NULL 可",
    "what": "失敗した処理の名前（例: bind）",
    "error_number": "失敗時のエラーコード（Linux は errno、Windows は WSA のコード）"
  },
  "副作用": { "error": "失敗の理由を書き込む" }
}
*/
void set_system_error(std::string* error, const char* what, int error_number) {
    if (error != nullptr) {
#if defined(_WIN32)
        *error = std::string(what) + "に失敗しました: " + std::system_category().message(error_number);
#else
        *error = std::string(what) + "に失敗しました: " + std::strerror(error_number);
#endif
    }
}

/*
{
  "責務": { "close_socket": "ソケットを閉じる" },
  "処理": ["Linux は close、Windows は closesocket を呼ぶ", "無効なソケットなら何もしない"],
  "引数": { "fd": "閉じるソケット" },
  "副作用": { "fd": "OS のソケットを解放する" }
}
*/
void close_socket(NativeSocket fd) {
    if (fd == kInvalidNativeSocket) {
        return;
    }
#if defined(_WIN32)
    ::closesocket(fd);
#else
    ::close(fd);
#endif
}

/*
{
  "責務": { "shutdown_socket": "ソケットの送受信を止め、待機中の recv を起こす" },
  "処理": ["Linux は SHUT_RDWR、Windows は SD_BOTH で shutdown を呼ぶ"],
  "引数": { "fd": "止める接続またはソケット" },
  "副作用": { "fd": "送受信を止める（閉じはしない）" }
}
*/
void shutdown_socket(NativeSocket fd) {
#if defined(_WIN32)
    ::shutdown(fd, SD_BOTH);
#else
    ::shutdown(fd, SHUT_RDWR);
#endif
}

/*
{
  "責務": { "set_socket_timeouts": "受信と送信の待ち時間を秒単位で設定する" },
  "処理": ["Linux は timeval を、Windows はミリ秒の DWORD を SO_RCVTIMEO と SO_SNDTIMEO に設定する"],
  "引数": {
    "fd": "設定する接続",
    "seconds": "待ち時間の上限（秒）"
  },
  "副作用": { "ソケット": "受信と送信の待ち時間のオプションを変える" }
}
*/
void set_socket_timeouts(NativeSocket fd, unsigned seconds) {
#if defined(_WIN32)
    const DWORD milliseconds = static_cast<DWORD>(seconds) * 1000U;
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&milliseconds), sizeof milliseconds);
    ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&milliseconds), sizeof milliseconds);
#else
    timeval timeout{};
    timeout.tv_sec = static_cast<time_t>(seconds);
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
    ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof timeout);
#endif
}

/*
{
  "責務": { "receive_bytes": "接続から最大 size バイトを受け取る" },
  "処理": ["Linux は recv を、Windows は長さを int にして recv を呼ぶ", "フラグは 0 にする"],
  "引数": {
    "fd": "受信する接続",
    "data": "受け取ったバイト列を書く先頭",
    "size": "受け取る最大バイト数"
  },
  "戻り値": { "received": "受け取ったバイト数。0 は相手の切断、負は割り込み・タイムアウト・エラー" }
}
*/
std::ptrdiff_t receive_bytes(NativeSocket fd, char* data, std::size_t size) {
#if defined(_WIN32)
    return ::recv(fd, data, static_cast<int>(size), 0);
#else
    return ::recv(fd, data, size, 0);
#endif
}

/*
{
  "責務": { "send_bytes": "接続へ最大 size バイトを送る" },
  "処理": [
    "Linux は MSG_NOSIGNAL を付けて send を呼ぶ",
    "Windows は長さを int にし、SIGPIPE が起きないためフラグは 0 にする"
  ],
  "引数": {
    "fd": "送信先の接続",
    "data": "送るバイト列の先頭",
    "size": "送るバイト数"
  },
  "戻り値": { "sent": "送ったバイト数。負はエラー、0 以下は送れなかったことを表す" }
}
*/
std::ptrdiff_t send_bytes(NativeSocket fd, const char* data, std::size_t size) {
#if defined(_WIN32)
    return ::send(fd, data, static_cast<int>(size), 0);
#else
    return ::send(fd, data, size, MSG_NOSIGNAL);
#endif
}

/*
{
  "責務": { "send_all": "文字列の全体を fd へ送る" },
  "処理": ["送信済みのバイト数を数えながら、全体が届くまで send_bytes を繰り返す", "割り込みの失敗は再試行する"],
  "引数": {
    "fd": "送信先の接続",
    "data": "送るバイト列"
  },
  "戻り値": { "sent": "全体を送れたら true。途中で失敗したら false" },
  "エラー": { "送信失敗": "0 以下の戻り値や割り込み以外のエラーで false を返す" }
}
*/
bool send_all(NativeSocket fd, std::string_view data) {
    std::size_t sent_total = 0;
    while (sent_total < data.size()) {
        const std::ptrdiff_t sent = send_bytes(fd, data.data() + sent_total, data.size() - sent_total);
        if (sent < 0 && is_interrupted(last_socket_error())) {
            continue;
        }
        if (sent <= 0) {
            return false;
        }
        sent_total += static_cast<std::size_t>(sent);
    }
    return true;
}

#if defined(_WIN32)

/*
{
  "責務": { "ensure_winsock": "Winsock をプロセスで一度だけ 2.2 で初期化する" },
  "処理": [
    "初回の呼び出しで WSAStartup を呼び、結果を保存する",
    "2回目以降は保存した結果を返す"
  ],
  "引数": { "error": "失敗時の理由を書く出力先。NULL 可" },
  "戻り値": { "ok": "初期化できていれば true" },
  "副作用": { "Winsock": "プロセス全体で1回 WSAStartup を呼ぶ。WSACleanup はプロセスの終了に任せる" },
  "エラー": { "失敗": "WSAStartup の戻り値を error に書き、false を返す" }
}
*/
bool ensure_winsock(std::string* error) {
    static const int result = [] {
        WSADATA data{};
        return WSAStartup(MAKEWORD(2, 2), &data);
    }();
    if (result != 0) {
        if (error != nullptr) {
            *error = "WSAStartup に失敗しました（コード " + std::to_string(result) + "）";
        }
        return false;
    }
    return true;
}

#endif

#endif

} // namespace

TcpLineServer::TcpLineServer(kt_runtime* runtime, std::uint64_t* next_sequence, std::mutex& runtime_mutex,
                             TcpLineServerOptions options)
    : runtime_(runtime), next_sequence_(next_sequence), runtime_mutex_(runtime_mutex), options_(options) {}

TcpLineServer::~TcpLineServer() {
    stop();
}

std::uint16_t TcpLineServer::port() const noexcept {
    return port_;
}

#if defined(__linux__) || defined(_WIN32)

bool TcpLineServer::start(std::uint16_t port, std::string* error) {
    if (runtime_ == nullptr || next_sequence_ == nullptr) {
        if (error != nullptr) {
            *error = "runtime または next_sequence が NULL です";
        }
        return false;
    }
#if defined(_WIN32)
    if (!ensure_winsock(error)) {
        return false;
    }
#endif
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        if (running_) {
            if (error != nullptr) {
                *error = "既に待ち受けています";
            }
            return false;
        }
    }

    // 待ち受けは 127.0.0.1 だけに限る（外部のアドレスへは開かない）
    const NativeSocket fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd == kInvalidNativeSocket) {
        set_system_error(error, "ソケットの作成", last_socket_error());
        return false;
    }
    // 再起動の直後でも同じポートを使えるようにする。Windows の SO_REUSEADDR は同じポートを別のプロセスと共有できてしまうため使わない
#if !defined(_WIN32)
    const int reuse = 1;
    ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof reuse);
#endif

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::bind(fd, reinterpret_cast<sockaddr*>(&address), sizeof address) != 0) {
        const int saved_error = last_socket_error();
        close_socket(fd);
        set_system_error(error, "bind", saved_error);
        return false;
    }
    if (::listen(fd, kListenBacklog) != 0) {
        const int saved_error = last_socket_error();
        close_socket(fd);
        set_system_error(error, "listen", saved_error);
        return false;
    }

    // port 0 のときは OS が割り当てたポートを取得する
    sockaddr_in bound{};
    socklen_t bound_length = sizeof bound;
    if (::getsockname(fd, reinterpret_cast<sockaddr*>(&bound), &bound_length) != 0) {
        const int saved_error = last_socket_error();
        close_socket(fd);
        set_system_error(error, "getsockname", saved_error);
        return false;
    }

    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        listen_fd_ = fd;
        port_ = ntohs(bound.sin_port);
        running_ = true;
    }
    accept_thread_ = std::thread(&TcpLineServer::accept_loop, this);
    return true;
}

void TcpLineServer::stop() {
    NativeSocket listen_fd = kInvalidNativeSocket;
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        if (!running_) {
            return;
        }
        running_ = false;
        listen_fd = listen_fd_;
#if defined(_WIN32)
        // Windows では shutdown で待機中の accept が起きないため、閉じて起こす。閉じた後は listen_fd_ を無効にする
        close_socket(listen_fd);
        listen_fd_ = kInvalidNativeSocket;
#else
        // shutdown で accept を起こす（Linux では EINVAL で戻る）
        shutdown_socket(listen_fd);
#endif
    }

    if (accept_thread_.joinable()) {
        accept_thread_.join();
    }

    std::unique_lock<std::mutex> lock(state_mutex_);
    close_socket(listen_fd_);
    listen_fd_ = kInvalidNativeSocket;
    // 処理中の接続の recv を起こす。閉じるのは各接続スレッドが finish_connection で行う
    for (const NativeSocket fd : active_fds_) {
        shutdown_socket(fd);
    }
    // すべての接続スレッドが登録を外すまで待つ（detach したスレッドが this を使い終えるため）
    idle_cv_.wait(lock, [this] { return active_fds_.empty(); });
}

void TcpLineServer::accept_loop() {
    while (true) {
        NativeSocket listen_fd = kInvalidNativeSocket;
        {
            std::lock_guard<std::mutex> lock(state_mutex_);
            if (!running_) {
                return;
            }
            listen_fd = listen_fd_;
        }

        const NativeSocket fd = ::accept(listen_fd, nullptr, nullptr);
        if (fd == kInvalidNativeSocket) {
            if (is_interrupted(last_socket_error())) {
                continue;
            }
            {
                std::lock_guard<std::mutex> lock(state_mutex_);
                if (!running_) {
                    return;
                }
            }
            // 停止以外の失敗（ファイル記述子の不足など）は短く待って再試行する
            std::cerr << "接続の受理に失敗しました\n";
            std::this_thread::sleep_for(kAcceptRetryDelay);
            continue;
        }

        // 無通信・送信の停止で接続が止まり続けないよう、待ち時間を設定する
        set_socket_timeouts(fd, options_.receive_timeout_seconds);

        bool accepted = false;
        {
            std::lock_guard<std::mutex> lock(state_mutex_);
            if (running_ && active_fds_.size() < options_.max_connections) {
                active_fds_.insert(fd);
                accepted = true;
            }
        }
        if (!accepted) {
            close_socket(fd);
            continue;
        }

        try {
            std::thread(&TcpLineServer::serve_connection, this, fd).detach();
        } catch (const std::system_error&) {
            std::cerr << "接続スレッドの作成に失敗しました\n";
            finish_connection(fd);
        }
    }
}

void TcpLineServer::serve_connection(NativeSocket fd) {
    JsonlLineFramer framer(options_.max_line_bytes);
    std::array<char, kReceiveChunkBytes> chunk{};
    bool open = true;

    while (open) {
        const std::ptrdiff_t received = receive_bytes(fd, chunk.data(), chunk.size());
        if (received < 0 && is_interrupted(last_socket_error())) {
            continue;
        }
        // 0 は相手の切断、負はタイムアウトやエラー。どちらもこの接続だけを閉じる
        if (received <= 0) {
            break;
        }

        framer.append(std::string_view(chunk.data(), static_cast<std::size_t>(received)));

        // 上限超過より前に確定した行は、先に処理して応答する
        while (open) {
            std::optional<std::string> line = framer.pop_line();
            if (!line) {
                break;
            }
            std::optional<std::string> response = submit_line(*line);
            if (!response) {
                open = false;
                break;
            }
            response->push_back('\n');
            if (!send_all(fd, *response)) {
                open = false;
            }
        }

        // 上限を超えた行はエラー応答を返してから接続を閉じる
        if (open && framer.status() == JsonlFramingStatus::LineTooLong) {
            std::string response(kLineTooLongResponse);
            response.push_back('\n');
            send_all(fd, response);
            open = false;
        }
    }

    finish_connection(fd);
}

std::optional<std::string> TcpLineServer::submit_line(std::string_view line) {
    std::vector<char> buffer(kInitialResponseCapacity);

    for (int attempt = 0; attempt < kMaxSubmitAttempts; ++attempt) {
        std::uint32_t response_length = 0;
        int32_t status = KT_INTERNAL_ERROR;
        {
            // ランタイムへの呼び出しは排他の内側で1つずつ行う
            std::lock_guard<std::mutex> lock(runtime_mutex_);
            status =
                kt_submit_jsonl_line(runtime_, line.data(), static_cast<std::uint32_t>(line.size()), next_sequence_,
                                     buffer.data(), static_cast<std::uint32_t>(buffer.size()), &response_length);
        }

        if (status == KT_OK) {
            return std::string(buffer.data(), response_length);
        }
        // 応答が入らなかった時は、必要長（NUL を含む）でバッファを確保し直して再試行する
        if (status == KT_OUT_OF_RANGE && response_length > buffer.size()) {
            buffer.resize(response_length);
            continue;
        }
        // 引数の不具合は実装の問題なので、接続を閉じて記録する（行の内容は記録しない）
        if (status == KT_INVALID_ARGUMENT) {
            std::cerr << "kt_submit_jsonl_line の引数が不正なため、接続を閉じます\n";
            return std::nullopt;
        }
        // メモリ不足・内部エラーは、この要求だけを失敗として応答する
        return std::string(kInternalErrorResponse);
    }

    return std::string(kInternalErrorResponse);
}

void TcpLineServer::finish_connection(NativeSocket fd) {
    std::lock_guard<std::mutex> lock(state_mutex_);
    active_fds_.erase(fd);
    close_socket(fd);
    if (active_fds_.empty()) {
        idle_cv_.notify_all();
    }
}

#else

// Linux と Windows 以外は未対応。待ち受けは開始できない
bool TcpLineServer::start(std::uint16_t port, std::string* error) {
    static_cast<void>(port);
    if (error != nullptr) {
        *error = "TCP 待ち受けは Linux と Windows だけ対応しています";
    }
    return false;
}

// 待ち受けていないため、何もしない
void TcpLineServer::stop() {}

#endif

} // namespace kadoka::tetris::runtime
