#include "kadoka/tetris/runtime/tcp_server.hpp"

#include <cstring>
#include <iostream>
#include <string>

#if defined(__linux__)
#include "kadoka/tetris/runtime/jsonl_framing.hpp"

#include <arpa/inet.h>
#include <array>
#include <cerrno>
#include <chrono>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#include <system_error>
#include <thread>
#include <unistd.h>
#include <vector>
#endif

namespace kadoka::tetris::runtime {

namespace {

#if defined(__linux__)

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
  "責務": { "set_system_error": "システムの失敗の理由を、処理名と errno の説明つきの文字列にして error へ書く" },
  "処理": ["error が NULL なら何もしない", "処理名と strerror の説明を連結して書く"],
  "引数": {
    "error": "失敗の理由を書く出力先。NULL 可",
    "what": "失敗した処理の名前（例: bind）",
    "error_number": "失敗時の errno の値"
  },
  "副作用": { "error": "失敗の理由を書き込む" }
}
*/
void set_system_error(std::string* error, const char* what, int error_number) {
    if (error != nullptr) {
        *error = std::string(what) + "に失敗しました: " + std::strerror(error_number);
    }
}

/*
{
  "責務": { "send_all": "文字列の全体を fd へ送る" },
  "処理": ["送信済みのバイト数を数えながら、全体が届くまで send を繰り返す", "EINTR は再試行する"],
  "引数": {
    "fd": "送信先の接続",
    "data": "送るバイト列"
  },
  "戻り値": { "sent": "全体を送れたら true。途中で失敗したら false" },
  "エラー": { "送信失敗": "0 以下の戻り値や EINTR 以外のエラーで false を返す" }
}
*/
bool send_all(int fd, std::string_view data) {
    std::size_t sent_total = 0;
    while (sent_total < data.size()) {
        const ssize_t sent = ::send(fd, data.data() + sent_total, data.size() - sent_total, MSG_NOSIGNAL);
        if (sent < 0 && errno == EINTR) {
            continue;
        }
        if (sent <= 0) {
            return false;
        }
        sent_total += static_cast<std::size_t>(sent);
    }
    return true;
}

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

#if defined(__linux__)

bool TcpLineServer::start(std::uint16_t port, std::string* error) {
    if (runtime_ == nullptr || next_sequence_ == nullptr) {
        if (error != nullptr) {
            *error = "runtime または next_sequence が NULL です";
        }
        return false;
    }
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
    const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        set_system_error(error, "ソケットの作成", errno);
        return false;
    }
    // 再起動の直後でも同じポートを使えるようにする
    const int reuse = 1;
    ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof reuse);

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::bind(fd, reinterpret_cast<sockaddr*>(&address), sizeof address) != 0) {
        const int saved_errno = errno;
        ::close(fd);
        set_system_error(error, "bind", saved_errno);
        return false;
    }
    if (::listen(fd, kListenBacklog) != 0) {
        const int saved_errno = errno;
        ::close(fd);
        set_system_error(error, "listen", saved_errno);
        return false;
    }

    // port 0 のときは OS が割り当てたポートを取得する
    sockaddr_in bound{};
    socklen_t bound_length = sizeof bound;
    if (::getsockname(fd, reinterpret_cast<sockaddr*>(&bound), &bound_length) != 0) {
        const int saved_errno = errno;
        ::close(fd);
        set_system_error(error, "getsockname", saved_errno);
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
    int listen_fd = -1;
    {
        std::lock_guard<std::mutex> lock(state_mutex_);
        if (!running_) {
            return;
        }
        running_ = false;
        listen_fd = listen_fd_;
        // shutdown で accept を起こす（Linux では EINVAL で戻る）
        ::shutdown(listen_fd, SHUT_RDWR);
    }

    if (accept_thread_.joinable()) {
        accept_thread_.join();
    }

    std::unique_lock<std::mutex> lock(state_mutex_);
    ::close(listen_fd_);
    listen_fd_ = -1;
    // 処理中の接続の recv を起こす。閉じるのは各接続スレッドが finish_connection で行う
    for (const int fd : active_fds_) {
        ::shutdown(fd, SHUT_RDWR);
    }
    // すべての接続スレッドが登録を外すまで待つ（detach したスレッドが this を使い終えるため）
    idle_cv_.wait(lock, [this] { return active_fds_.empty(); });
}

void TcpLineServer::accept_loop() {
    while (true) {
        int listen_fd = -1;
        {
            std::lock_guard<std::mutex> lock(state_mutex_);
            if (!running_) {
                return;
            }
            listen_fd = listen_fd_;
        }

        const int fd = ::accept(listen_fd, nullptr, nullptr);
        if (fd < 0) {
            if (errno == EINTR) {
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
        timeval timeout{};
        timeout.tv_sec = static_cast<time_t>(options_.receive_timeout_seconds);
        ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
        ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof timeout);

        bool accepted = false;
        {
            std::lock_guard<std::mutex> lock(state_mutex_);
            if (running_ && active_fds_.size() < options_.max_connections) {
                active_fds_.insert(fd);
                accepted = true;
            }
        }
        if (!accepted) {
            ::close(fd);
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

void TcpLineServer::serve_connection(int fd) {
    JsonlLineFramer framer(options_.max_line_bytes);
    std::array<char, kReceiveChunkBytes> chunk{};
    bool open = true;

    while (open) {
        const ssize_t received = ::recv(fd, chunk.data(), chunk.size(), 0);
        if (received < 0 && errno == EINTR) {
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
            status = kt_submit_jsonl_line(runtime_, line.data(), static_cast<std::uint32_t>(line.size()),
                                          next_sequence_, buffer.data(),
                                          static_cast<std::uint32_t>(buffer.size()), &response_length);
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

void TcpLineServer::finish_connection(int fd) {
    std::lock_guard<std::mutex> lock(state_mutex_);
    active_fds_.erase(fd);
    ::close(fd);
    if (active_fds_.empty()) {
        idle_cv_.notify_all();
    }
}

#else

// Linux 以外（Windows を含む）は未対応。待ち受けは開始できない
bool TcpLineServer::start(std::uint16_t port, std::string* error) {
    static_cast<void>(port);
    if (error != nullptr) {
        *error = "TCP 待ち受けは Linux だけ対応しています（Windows は未対応）";
    }
    return false;
}

// 待ち受けていないため、何もしない
void TcpLineServer::stop() {}

#endif

} // namespace kadoka::tetris::runtime
