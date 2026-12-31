# Windows 向けの実行時 DLL 配置。
# 目的: SDL2 の DLL を実行ファイルの隣へコピーし、配布フォルダだけで exe を起動できるようにする。
# 使い方: CMakeLists.txt で include() した後、SDL2 を使う実行ファイルごとに
#   kadoka_copy_sdl2_runtime(<ターゲット名>) を呼ぶ。
# Linux など WIN32 でない環境では何もしない。

# 関数: kadoka_copy_sdl2_runtime
# 責務: Windows のとき、SDL2 の DLL をビルド後に実行ファイルの隣へコピーする。
# 処理:
#   1. WIN32 でなければ何もせず戻る。
#   2. SDL2::SDL2 が無ければ警告を出して戻る（ビルドは止めない）。
#   3. DLL の場所を次の順で決める。
#      a. SDL2::SDL2 が SHARED_LIBRARY なら $<TARGET_FILE:SDL2::SDL2>（IMPORTED_LOCATION を参照する）。
#      b. それ以外は IMPORTED_LOCATION_RELEASE、IMPORTED_LOCATION の順に見る。
#      c. どれも空なら find_file で SDL2.dll を探す（キャッシュ変数 KADOKA_SDL2_DLL_DIR を優先ヒントにする）。
#   4. DLL が見つからなければ警告を出して戻る。
#   5. 対象ターゲットの POST_BUILD で copy_if_different により実行ファイルの隣へコピーする。
# 引数:
#   target_name: DLL を隣へ置く実行ファイルのターゲット名。
# 戻り値: なし。
# 副作用: 対象ターゲットに POST_BUILD のコピー手順を追加する。
# エラー: DLL が見つからない場合は WARNING のみ（配布物の確認は段階 1 の手動検証で行う）。
function(kadoka_copy_sdl2_runtime target_name)
    if(NOT WIN32)
        return()
    endif()

    if(NOT TARGET SDL2::SDL2)
        message(WARNING "kadoka_copy_sdl2_runtime: SDL2::SDL2 が無いため DLL をコピーしません")
        return()
    endif()

    get_target_property(_kadoka_sdl2_type SDL2::SDL2 TYPE)
    set(_kadoka_sdl2_dll "")
    if(_kadoka_sdl2_type STREQUAL "SHARED_LIBRARY")
        set(_kadoka_sdl2_dll "$<TARGET_FILE:SDL2::SDL2>")
    else()
        get_target_property(_kadoka_sdl2_loc SDL2::SDL2 IMPORTED_LOCATION_RELEASE)
        if(NOT _kadoka_sdl2_loc)
            get_target_property(_kadoka_sdl2_loc SDL2::SDL2 IMPORTED_LOCATION)
        endif()
        if(_kadoka_sdl2_loc AND _kadoka_sdl2_loc MATCHES "\\.dll$")
            set(_kadoka_sdl2_dll "${_kadoka_sdl2_loc}")
        endif()
    endif()

    if(NOT _kadoka_sdl2_dll)
        find_file(_kadoka_sdl2_found_dll
            NAMES SDL2.dll
            HINTS "${KADOKA_SDL2_DLL_DIR}"
            PATH_SUFFIXES bin lib
            NO_CACHE)
        if(_kadoka_sdl2_found_dll)
            set(_kadoka_sdl2_dll "${_kadoka_sdl2_found_dll}")
        endif()
    endif()

    if(NOT _kadoka_sdl2_dll)
        message(WARNING "kadoka_copy_sdl2_runtime: SDL2.dll が見つからないため ${target_name} へコピーしません")
        return()
    endif()

    add_custom_command(TARGET ${target_name} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${_kadoka_sdl2_dll}"
            "$<TARGET_FILE_DIR:${target_name}>")
endfunction()
