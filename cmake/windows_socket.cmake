# Windows 向けのソケット設定。
# 目的: TCP の待ち受け（JSONL の TCP 入口）で必要な ws2_32 を、Windows のビルドだけにリンクする。
# 使い方: CMakeLists.txt で include() した後、TCP を使う実行ファイルごとに
#   kadoka_link_windows_socket(<ターゲット名>) を呼ぶ。
# Linux など WIN32 でない環境では何もしない（POSIX のソケットは標準ライブラリに含まれるため）。

# 関数: kadoka_link_windows_socket
# 責務: Windows のとき、対象ターゲットに ws2_32 をリンクする。
# 処理:
#   1. WIN32 のときだけ target_link_libraries(... PRIVATE ws2_32) を呼ぶ。
#   2. WIN32 でなければ何もしない。
# 引数:
#   target_name: ws2_32 をリンクするターゲット名。
# 戻り値: なし。
# 副作用: 対象ターゲットのリンク依存に ws2_32 を追加する（Windows のみ）。
# エラー: 対象ターゲットが存在しない場合は CMake の通常のエラーになる。
function(kadoka_link_windows_socket target_name)
    if(WIN32)
        target_link_libraries(${target_name} PRIVATE ws2_32)
    endif()
endfunction()
