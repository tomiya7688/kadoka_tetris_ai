#pragma once

#include "kadoka/tetris/runtime/c_api.h"

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <thread>

namespace kadoka::tetris::runtime {

/*
{
  "責務": { "TcpLineServerOptions": "TCP 待ち受けの行の上限・接続数・待ち時間の設定をまとめる" },
  "フィールド": {
    "max_line_bytes": "1行の上限バイト数（改行と CR を除く）",
    "max_connections": "同時に処理する接続数の上限。超えた接続は直ちに閉じる",
    "receive_timeout_seconds": "受信と送信の待ち時間の上限（秒）。無通信の接続はこの時間で閉じる"
  },
  "補足": ["既定値は JSONL_TCP待ち受け.md の案の値（4096 バイト、16 接続、60 秒）"]
}
*/
struct TcpLineServerOptions {
    std::size_t max_line_bytes = 4096;
    std::size_t max_connections = 16;
    unsigned receive_timeout_seconds = 60;
};

/*
{
  "責務": { "NativeSocket": "OS のソケットを表す型。Linux は int の fd、Windows は Winsock の SOCKET（UINT_PTR）" },
  "補足": [
    "kInvalidNativeSocket は無効なソケットを表す値。Linux は -1、Windows は INVALID_SOCKET と同じ値",
    "Windows 分岐だけ Winsock の型を使い、Winsock のヘッダは .cpp 側だけで読む"
  ]
}
*/
#if defined(_WIN32)
using NativeSocket = std::uintptr_t;
constexpr NativeSocket kInvalidNativeSocket = ~static_cast<NativeSocket>(0);
#else
using NativeSocket = int;
constexpr NativeSocket kInvalidNativeSocket = -1;
#endif

/*
{
  "責務": { "TcpLineServer": "127.0.0.1 で待ち受け、1接続ずつ受けた各行を kt_submit_jsonl_line へ渡し、応答を1行ずつ返す" },
  "フィールド": {
    "runtime_": "呼び出し側が所有する kt_runtime のハンドル。サーバは解放しない",
    "next_sequence_": "呼び出し側が所有する次の sequence 番号へのポインタ",
    "runtime_mutex_": "ランタイムへの呼び出しを直列化する排他。ゲームループと共有する",
    "options_": "行の上限・接続数・待ち時間の設定",
    "listen_fd_": "待ち受けソケット。未開始のときは kInvalidNativeSocket",
    "port_": "実際に待ち受けているポート番号",
    "running_": "待ち受け中かどうか。state_mutex_ で守る",
    "accept_thread_": "接続を受理するスレッド",
    "active_fds_": "処理中の接続のファイル記述子の集合。state_mutex_ で守る",
    "state_mutex_": "running_・active_fds_・listen_fd_ を守る mutex",
    "idle_cv_": "処理中の接続が0になったことを通知する条件変数"
  },
  "処理": [
    "start で 127.0.0.1 の指定ポートを待ち受け、実際のポートを port_ に保存する",
    "accept_loop が接続を受理し、上限内なら接続ごとのスレッドを作る",
    "serve_connection が受信バイト列を行に分割し、行ごとに submit_line で応答を得て送る",
    "stop が受理を止め、処理中の接続を閉じてから、すべての接続スレッドの終了を待つ"
  ],
  "副作用": {
    "runtime_": "submit_line の中で kt_submit_jsonl_line により変更される（排他の内側で行う）",
    "next_sequence_": "成功した要求ごとに kt_submit_jsonl_line が1進める",
    "ソケット": "start で待ち受けソケットを開き、stop で閉じる。接続ごとにソケットを開いて閉じる"
  },
  "エラー": {
    "start の失敗": "ポート使用中・権限なし・Linux と Windows 以外の環境では false を返し、error に理由を書く",
    "KT_INVALID_ARGUMENT": "その接続を閉じ、件数と理由だけを標準エラーへ記録する。行の内容は記録しない"
  },
  "補足": [
    "start と stop は同じスレッドから呼ぶ。待ち受け中の接続処理は別スレッドで動く",
    "Linux（POSIX ソケット）と Windows（Winsock）を実装する。それ以外の環境では start は常に失敗する",
    "1接続の中では要求を順に処理するため、応答の順序は要求の順序と同じになる",
    "追加ライブラリは使わない。CMake への登録は統合担当が行う"
  ]
}
*/
class TcpLineServer {
  public:
    /*
    {
      "責務": { "TcpLineServer": "ランタイムのハンドルと sequence、排他、設定を受け取ってサーバを作る（まだ待ち受けない）" },
      "処理": ["参照と設定を保持する", "待ち受けソケットは開かない"],
      "引数": {
        "runtime": "kt_create で作成したハンドル。NULL なら start が失敗する",
        "next_sequence": "呼び出し側が所有する次の sequence 番号。NULL なら start が失敗する",
        "runtime_mutex": "ランタイムへの呼び出しを直列化する排他。サーバより長く生きること",
        "options": "行の上限・接続数・待ち時間の設定"
      },
      "補足": ["runtime と next_sequence の寿命は、サーバの寿命より長くすること"]
    }
    */
    TcpLineServer(kt_runtime* runtime, std::uint64_t* next_sequence, std::mutex& runtime_mutex,
                  TcpLineServerOptions options = {});

    /*
    {
      "責務": { "~TcpLineServer": "待ち受けを止め、処理中の接続の終了を待ってから破棄する" },
      "処理": ["stop を呼ぶ"]
    }
    */
    ~TcpLineServer();

    TcpLineServer(const TcpLineServer&) = delete;
    TcpLineServer& operator=(const TcpLineServer&) = delete;

    /*
    {
      "責務": { "start": "127.0.0.1 の指定ポートで待ち受けを開始する" },
      "処理": [
        "runtime・next_sequence が NULL なら失敗にする",
        "既に待ち受け中なら失敗にする",
        "ソケットを作り、SO_REUSEADDR を設定して 127.0.0.1 に bind し、listen する",
        "getsockname で実際のポートを取得して port_ に保存する",
        "accept_loop を別スレッドで起動する"
      ],
      "引数": {
        "port": "待ち受けるポート番号。0 のときは OS が割り当て、port() で取得できる",
        "error": "失敗時の理由を書く出力先。NULL 可"
      },
      "戻り値": { "bool": "待ち受けを開始できたら true。失敗したら false" },
      "副作用": { "listen_fd_": "待ち受けソケットを保持する", "accept_thread_": "受理スレッドを起動する" },
      "エラー": { "失敗": "ポート使用中、権限なし、Linux と Windows 以外の環境では false を返す" },
      "補足": ["start と stop は同じスレッドから呼ぶ"]
    }
    */
    bool start(std::uint16_t port, std::string* error);

    /*
    {
      "責務": { "stop": "受理を止め、処理中の接続を閉じ、すべての接続スレッドの終了を待つ" },
      "処理": [
        "running_ を false にし、待ち受けソケットを shutdown して受理スレッドを起こす",
        "受理スレッドを join する",
        "待ち受けソケットを閉じる",
        "処理中の接続を shutdown して受信を起こす",
        "active_fds_ が空になるまで待つ"
      ],
      "副作用": { "running_": "false にする", "listen_fd_": "閉じて -1 にする", "active_fds_": "接続の終了を待つ" },
      "補足": ["待ち受けていない状態で呼んでも何もしない", "何度呼んでもよい"]
    }
    */
    void stop();

    /*
    {
      "責務": { "port": "実際に待ち受けているポート番号を返す" },
      "処理": ["port_ をそのまま返す"],
      "戻り値": { "port": "start で確定したポート番号。未開始なら 0。停止後も最後の値を返す" },
      "補足": ["start の返り値が true になった後に読む"]
    }
    */
    std::uint16_t port() const noexcept;

  private:
    /*
    {
      "責務": { "accept_loop": "待ち受けソケットから接続を受理し、接続ごとの処理を起動する" },
      "処理": [
        "running_ が false になったら終了する",
        "accept し、EINTR は再試行する。その他の失敗は短く待って続ける",
        "受信と送信の待ち時間を設定する",
        "上限内なら active_fds_ に登録し、接続スレッドを detach で起動する。超えたら閉じる"
      ],
      "副作用": { "active_fds_": "接続を登録する", "ソケット": "超過した接続を閉じる" },
      "エラー": { "起動失敗": "接続スレッドを作れなかった場合は、その接続を閉じてログに残す" }
    }
    */
    void accept_loop();

    /*
    {
      "責務": { "serve_connection": "1接続の受信・行分割・応答送信を行い、終わったら接続を片付ける" },
      "処理": [
        "受信バイト列を JsonlLineFramer へ追加する",
        "確定した行を順に submit_line で処理し、応答と改行を送る",
        "行が上限を超えたら、それまでの行を処理した後でエラー応答を送って閉じる",
        "相手の切断、タイムアウト、送信失敗では閉じる",
        "最後に finish_connection を呼ぶ"
      ],
      "引数": { "fd": "受理した接続のファイル記述子。この関数の中で閉じる" },
      "副作用": { "ソケット": "接続を閉じる" },
      "補足": ["途中で切れた行（改行で終わらない末尾）は処理せず破棄する"]
    }
    */
    void serve_connection(NativeSocket fd);

    /*
    {
      "責務": { "submit_line": "1行を kt_submit_jsonl_line へ渡し、応答 JSON を得る" },
      "処理": [
        "1024 バイトの応答バッファで呼ぶ（排他の内側で行う）",
        "KT_OUT_OF_RANGE なら、必要長でバッファを確保し直して同じ行をもう一度渡す",
        "KT_INVALID_ARGUMENT なら接続を閉じるため nullopt を返す",
        "KT_OUT_OF_MEMORY・KT_INTERNAL_ERROR ならその要求だけの内部エラー応答を返す"
      ],
      "引数": { "line": "改行と CR を除いた1行の JSONL 要求" },
      "戻り値": { "response": "改行を含まない応答 JSON。接続を閉じる場合は nullopt" },
      "副作用": { "runtime_": "kt_submit_jsonl_line により変更されうる", "next_sequence_": "成功時に1進む" },
      "エラー": { "KT_INVALID_ARGUMENT": "実装の不具合として標準エラーに記録し、nullopt を返す" },
      "補足": ["エラー応答は副作用を持たないため、バッファ不足で再試行しても二重投入にならない"]
    }
    */
    std::optional<std::string> submit_line(std::string_view line);

    /*
    {
      "責務": { "finish_connection": "処理が終わった接続を登録から外し、ソケットを閉じ、全体の終了を通知する" },
      "処理": [
        "active_fds_ から fd を除く",
        "fd を閉じる",
        "active_fds_ が空になったら idle_cv_ で通知する"
      ],
      "引数": { "fd": "終わった接続のファイル記述子" },
      "副作用": { "active_fds_": "fd を除く", "ソケット": "fd を閉じる" },
      "補足": ["閉じるのは登録を外した後で、同じ lock の内側で行う。stop が別の接続を閉じないようにするため"]
    }
    */
    void finish_connection(NativeSocket fd);

    kt_runtime* runtime_;
    std::uint64_t* next_sequence_;
    std::mutex& runtime_mutex_;
    TcpLineServerOptions options_;

    NativeSocket listen_fd_ = kInvalidNativeSocket;
    std::uint16_t port_ = 0;
    bool running_ = false;
    std::thread accept_thread_;

    std::set<NativeSocket> active_fds_;
    std::mutex state_mutex_;
    std::condition_variable idle_cv_;
};

} // namespace kadoka::tetris::runtime
