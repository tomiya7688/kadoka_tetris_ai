cmake_minimum_required(VERSION 3.20)

project(KadokaTetrisAI LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Keep UTF-8 sources and string literals independent of the Windows code page.
if(MSVC)
    add_compile_options(/utf-8)
endif()

option(KADOKA_ENABLE_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
if(KADOKA_ENABLE_SANITIZERS)
    if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang" AND NOT MSVC)
        add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
        add_link_options(-fsanitize=address,undefined)
    else()
        message(FATAL_ERROR "KADOKA_ENABLE_SANITIZERS requires GCC or non-MSVC Clang")
    endif()
endif()

add_library(kadoka_tetris_core
    core/src/active_piece.cpp
    core/src/attack_rules.cpp
    core/src/board.cpp
    core/src/board_evaluator.cpp
    core/src/board_occupancy.cpp
    core/src/board_scoring.cpp
    core/src/placement_search.cpp
    core/src/placement_clear.cpp
    core/src/cpu_search.cpp
    core/src/cpu_monte_carlo.cpp
    core/src/versus_mode.cpp
    core/src/search_profile.cpp
    core/src/lookahead_search.cpp
    core/src/benchmark_metrics.cpp
    core/src/cpu_reachable_search.cpp
    core/src/cpu_readiness_selection.cpp
    core/src/reachable_placement.cpp
    core/src/tspin_readiness.cpp
    core/src/perfect_clear_readiness.cpp
    core/src/attack_context.cpp
    core/src/solo_score.cpp
    core/src/solo_level.cpp
    core/src/random_stream.cpp
    core/src/placement_regret.cpp
    core/src/cpu_controller.cpp
    core/src/attack_planner.cpp
    core/src/placement_rules.cpp
    core/src/combat_rules.cpp
    core/src/game_state.cpp
    core/src/gravity_policy.cpp
    core/src/seven_bag.cpp
    core/src/tetromino.cpp
    core/src/versus_session.cpp
)

target_include_directories(kadoka_tetris_core
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/core/include
)

target_compile_features(kadoka_tetris_core PUBLIC cxx_std_20)

add_library(kadoka_tetris_runtime
    runtime/src/data_paths.cpp
    runtime/src/input_bindings.cpp
    runtime/src/json_min.cpp
    runtime/src/versus_autoplay.cpp
    runtime/src/cpu_config.cpp
    runtime/src/config_file.cpp
    runtime/src/input_config.cpp
    runtime/src/jsonl_request.cpp
    runtime/src/jsonl_framing.cpp
    runtime/src/tcp_server.cpp
    runtime/src/listen_options.cpp
    runtime/src/tcp_startup_plan.cpp
    runtime/src/versus_result_json.cpp
    runtime/src/versus_response.cpp
    runtime/src/standard_cpu_loader.cpp
    runtime/src/jsonl_dispatch.cpp
    runtime/src/versus_result_request.cpp
    runtime/src/cpu_weights.cpp
    runtime/src/headless_runtime.cpp
    runtime/src/observation.cpp
    runtime/src/benchmark_report.cpp
    runtime/src/cpu_action_runner.cpp
    runtime/src/input_file_loader.cpp
    runtime/src/benchmark_runner.cpp
    core/src/placement_actions.cpp
)

target_include_directories(kadoka_tetris_runtime
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/runtime/include
)

target_link_libraries(kadoka_tetris_runtime PUBLIC kadoka_tetris_core)

target_compile_features(kadoka_tetris_runtime PUBLIC cxx_std_20)

# The learning bridge candidate has no Python headers or runtime dependency.
set_target_properties(kadoka_tetris_core kadoka_tetris_runtime PROPERTIES POSITION_INDEPENDENT_CODE ON)
add_library(kadoka_tetris_bridge SHARED runtime/src/c_api.cpp)
target_compile_definitions(kadoka_tetris_bridge PRIVATE KADOKA_TETRIS_C_API_BUILD)
target_link_libraries(kadoka_tetris_bridge PRIVATE kadoka_tetris_runtime)
target_include_directories(kadoka_tetris_bridge PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/runtime/include)

add_executable(kadoka_tetris_runtime_benchmark
    benchmarks_cpp/headless_runtime_benchmark.cpp
)
target_link_libraries(kadoka_tetris_runtime_benchmark PRIVATE kadoka_tetris_runtime)

include(CTest)

if(BUILD_TESTING)
    # {
    #   責務: [kadoka_add_cpp_test: assert検査を有効にしたC++テストをCTestへ登録する]
    #   処理: [1: 実行ファイルを定義する 2: テストだけでNDEBUGを解除する 3: 必要なlibraryを接続してCTestへ登録する]
    #   引数: [target_name: テスト名 source_file: テストのsource ARGN: 接続するlibraryの一覧]
    #   戻り値: [なし]
    # }
    function(kadoka_add_cpp_test target_name source_file)
        add_executable(${target_name} ${source_file})
        if(MSVC)
            target_compile_options(${target_name} PRIVATE /UNDEBUG)
        else()
            target_compile_options(${target_name} PRIVATE -UNDEBUG)
        endif()
        if(ARGN)
            target_link_libraries(${target_name} PRIVATE ${ARGN})
        endif()
        add_test(NAME ${target_name} COMMAND ${target_name})
    endfunction()

    kadoka_add_cpp_test(kadoka_tetris_assertions_enabled_tests
        tests_cpp/assertions_enabled_test.cpp)
    kadoka_add_cpp_test(kadoka_tetris_c_api_tests tests_cpp/c_api_test.cpp
        kadoka_tetris_bridge kadoka_tetris_runtime)
    kadoka_add_cpp_test(kadoka_tetris_attack_rules_tests tests_cpp/attack_rules_test.cpp
        kadoka_tetris_core)
    kadoka_add_cpp_test(kadoka_tetris_data_paths_tests tests_cpp/data_paths_test.cpp
        kadoka_tetris_runtime)
    kadoka_add_cpp_test(kadoka_tetris_input_bindings_tests tests_cpp/input_bindings_test.cpp
        kadoka_tetris_runtime)
    kadoka_add_cpp_test(kadoka_tetris_board_evaluator_tests tests_cpp/board_evaluator_test.cpp
        kadoka_tetris_core)
    kadoka_add_cpp_test(kadoka_tetris_board_occupancy_tests tests_cpp/board_occupancy_test.cpp
        kadoka_tetris_core)
    kadoka_add_cpp_test(kadoka_tetris_board_layout_tests tests_cpp/board_layout_test.cpp
        kadoka_tetris_view)
    kadoka_add_cpp_test(kadoka_tetris_hud_layout_tests tests_cpp/hud_layout_test.cpp
        kadoka_tetris_view)
    kadoka_add_cpp_test(kadoka_tetris_board_scoring_tests tests_cpp/board_scoring_test.cpp
        kadoka_tetris_core)
    kadoka_add_cpp_test(kadoka_tetris_placement_search_tests tests_cpp/placement_search_test.cpp
        kadoka_tetris_core)
    kadoka_add_cpp_test(kadoka_tetris_placement_clear_tests tests_cpp/placement_clear_test.cpp
        kadoka_tetris_core)
    kadoka_add_cpp_test(kadoka_tetris_reachable_placement_tests tests_cpp/reachable_placement_test.cpp         kadoka_tetris_core)
    kadoka_add_cpp_test(kadoka_tetris_tspin_readiness_tests tests_cpp/tspin_readiness_test.cpp         kadoka_tetris_core)
    kadoka_add_cpp_test(kadoka_tetris_perfect_clear_readiness_tests tests_cpp/perfect_clear_readiness_test.cpp         kadoka_tetris_core)
    kadoka_add_cpp_test(kadoka_tetris_attack_context_tests tests_cpp/attack_context_test.cpp         kadoka_tetris_core)
    kadoka_add_cpp_test(kadoka_tetris_cpu_controller_tests tests_cpp/cpu_controller_test.cpp         kadoka_tetris_core)
    kadoka_add_cpp_test(kadoka_tetris_placement_actions_tests tests_cpp/placement_actions_test.cpp         kadoka_tetris_runtime)
    kadoka_add_cpp_test(kadoka_tetris_status_layout_tests tests_cpp/status_layout_test.cpp         kadoka_tetris_view)
    kadoka_add_cpp_test(kadoka_tetris_benchmark_metrics_tests tests_cpp/benchmark_metrics_test.cpp         kadoka_tetris_core)
    kadoka_add_cpp_test(kadoka_tetris_cpu_reachable_search_tests tests_cpp/cpu_reachable_search_test.cpp         kadoka_tetris_core)
    kadoka_add_cpp_test(kadoka_tetris_cpu_readiness_selection_tests tests_cpp/cpu_readiness_selection_test.cpp         kadoka_tetris_core)
    kadoka_add_cpp_test(kadoka_tetris_cpu_action_runner_tests tests_cpp/cpu_action_runner_test.cpp         kadoka_tetris_runtime)
    kadoka_add_cpp_test(kadoka_tetris_benchmark_report_tests tests_cpp/benchmark_report_test.cpp         kadoka_tetris_runtime)
    # 照合テストはデータのパスを引数で受けるため、ヘルパーを使わず登録する。
    add_executable(kadoka_tetris_tspin_golden_tests tests_cpp/tspin_golden_test.cpp)
    target_compile_options(kadoka_tetris_tspin_golden_tests PRIVATE -UNDEBUG)
    target_link_libraries(kadoka_tetris_tspin_golden_tests PRIVATE kadoka_tetris_core)
    add_test(NAME kadoka_tetris_tspin_golden_tests COMMAND kadoka_tetris_tspin_golden_tests ${CMAKE_SOURCE_DIR}/tests_cpp/data/tspin_golden.txt)
    add_executable(kadoka_tetris_pc_golden_tests tests_cpp/pc_golden_test.cpp)
    target_compile_options(kadoka_tetris_pc_golden_tests PRIVATE -UNDEBUG)
    target_link_libraries(kadoka_tetris_pc_golden_tests PRIVATE kadoka_tetris_core)
    add_test(NAME kadoka_tetris_pc_golden_tests COMMAND kadoka_tetris_pc_golden_tests ${CMAKE_SOURCE_DIR}/tests_cpp/data/pc_golden.txt)
    kadoka_add_cpp_test(kadoka_tetris_input_file_loader_tests tests_cpp/input_file_loader_test.cpp         kadoka_tetris_runtime)
    kadoka_add_cpp_test(kadoka_tetris_benchmark_runner_tests tests_cpp/benchmark_runner_test.cpp         kadoka_tetris_runtime)
    add_executable(kadoka_tetris_benchmark_cli app/benchmark/main_benchmark.cpp)
    target_link_libraries(kadoka_tetris_benchmark_cli PRIVATE kadoka_tetris_runtime)
    add_executable(kadoka_tetris_reachable_golden_tests tests_cpp/reachable_golden_test.cpp)
    target_compile_options(kadoka_tetris_reachable_golden_tests PRIVATE -UNDEBUG)
    target_link_libraries(kadoka_tetris_reachable_golden_tests PRIVATE kadoka_tetris_core)
    add_test(NAME kadoka_tetris_reachable_golden_tests COMMAND kadoka_tetris_reachable_golden_tests ${CMAKE_SOURCE_DIR}/tests_cpp/data/reachable_golden.txt)
    kadoka_add_cpp_test(kadoka_tetris_lookahead_search_tests tests_cpp/lookahead_search_test.cpp
        kadoka_tetris_core)
    kadoka_add_cpp_test(kadoka_tetris_search_profile_tests tests_cpp/search_profile_test.cpp
        kadoka_tetris_core)
    kadoka_add_cpp_test(kadoka_tetris_versus_mode_tests tests_cpp/versus_mode_test.cpp
        kadoka_tetris_core)
    kadoka_add_cpp_test(kadoka_tetris_cpu_search_tests tests_cpp/cpu_search_test.cpp
        kadoka_tetris_core)
    kadoka_add_cpp_test(kadoka_tetris_monte_carlo_planner_tests tests_cpp/monte_carlo_planner_test.cpp
        kadoka_tetris_core)
    kadoka_add_cpp_test(kadoka_tetris_attack_planner_tests tests_cpp/attack_planner_test.cpp
        kadoka_tetris_core)
    kadoka_add_cpp_test(kadoka_tetris_jsonl_dispatch_tests tests_cpp/jsonl_dispatch_test.cpp
        kadoka_tetris_runtime)
    kadoka_add_cpp_test(kadoka_tetris_cpu_weights_tests tests_cpp/cpu_weights_test.cpp
        kadoka_tetris_runtime)
    kadoka_add_cpp_test(kadoka_tetris_placement_rules_tests tests_cpp/placement_rules_test.cpp
        kadoka_tetris_core)
    kadoka_add_cpp_test(kadoka_tetris_json_min_tests tests_cpp/json_min_test.cpp
        kadoka_tetris_runtime)
    kadoka_add_cpp_test(kadoka_tetris_cpu_config_tests tests_cpp/cpu_config_test.cpp
        kadoka_tetris_runtime)
    kadoka_add_cpp_test(kadoka_tetris_config_file_tests tests_cpp/config_file_test.cpp
        kadoka_tetris_runtime)
    kadoka_add_cpp_test(kadoka_tetris_input_config_tests tests_cpp/input_config_test.cpp
        kadoka_tetris_runtime)
    kadoka_add_cpp_test(kadoka_tetris_jsonl_request_tests tests_cpp/jsonl_request_test.cpp
        kadoka_tetris_runtime)
    kadoka_add_cpp_test(kadoka_tetris_jsonl_framing_tests tests_cpp/jsonl_framing_test.cpp
        kadoka_tetris_runtime)
    kadoka_add_cpp_test(kadoka_tetris_jsonl_framing_overflow_tests tests_cpp/jsonl_framing_overflow_test.cpp
        kadoka_tetris_runtime kadoka_tetris_bridge)
    kadoka_add_cpp_test(kadoka_tetris_tcp_server_tests tests_cpp/tcp_server_test.cpp
        kadoka_tetris_runtime kadoka_tetris_bridge Threads::Threads)
    kadoka_add_cpp_test(kadoka_tetris_data_root_distribution_tests tests_cpp/data_root_distribution_test.cpp
        kadoka_tetris_runtime)
    kadoka_add_cpp_test(kadoka_tetris_rotation_kick_parity_tests tests_cpp/rotation_kick_parity_test.cpp
        kadoka_tetris_core)
    kadoka_add_cpp_test(kadoka_tetris_core_tests tests_cpp/core_board_test.cpp
        kadoka_tetris_core)
    kadoka_add_cpp_test(kadoka_tetris_game_state_tests tests_cpp/game_state_test.cpp
        kadoka_tetris_core)
    kadoka_add_cpp_test(kadoka_tetris_gravity_policy_tests tests_cpp/gravity_policy_test.cpp
        kadoka_tetris_core)
    kadoka_add_cpp_test(kadoka_tetris_headless_runtime_tests tests_cpp/headless_runtime_test.cpp
        kadoka_tetris_runtime)
    kadoka_add_cpp_test(kadoka_tetris_observation_tests tests_cpp/observation_test.cpp
        kadoka_tetris_runtime)
    kadoka_add_cpp_test(kadoka_tetris_versus_attack_pipeline_tests tests_cpp/versus_attack_pipeline_test.cpp         kadoka_tetris_core)
    kadoka_add_cpp_test(kadoka_tetris_solo_score_tests tests_cpp/solo_score_test.cpp         kadoka_tetris_core)
    kadoka_add_cpp_test(kadoka_tetris_solo_level_tests tests_cpp/solo_level_test.cpp kadoka_tetris_core)
    kadoka_add_cpp_test(kadoka_tetris_random_stream_tests tests_cpp/random_stream_test.cpp kadoka_tetris_core)
    # データのパスを引数で渡すため、引数なしの自動登録は使わない。
    add_executable(kadoka_tetris_attack_golden_tests tests_cpp/attack_golden_test.cpp)
    target_compile_options(kadoka_tetris_attack_golden_tests PRIVATE -UNDEBUG)
    target_link_libraries(kadoka_tetris_attack_golden_tests PRIVATE kadoka_tetris_core)
    add_test(NAME kadoka_tetris_attack_golden_data COMMAND kadoka_tetris_attack_golden_tests ${CMAKE_SOURCE_DIR}/tests_cpp/data/attack_golden.txt)
    kadoka_add_cpp_test(kadoka_tetris_placement_regret_tests tests_cpp/placement_regret_test.cpp kadoka_tetris_core)
    kadoka_add_cpp_test(kadoka_tetris_versus_session_tests tests_cpp/versus_session_test.cpp
        kadoka_tetris_core)
    kadoka_add_cpp_test(kadoka_tetris_versus_autoplay_tests tests_cpp/versus_autoplay_test.cpp kadoka_tetris_runtime)
    # {
    #   責務: [--versus の CLI 出力を検査するテストを ctest に登録する]
    #   処理: [1: テスト実行ファイルを定義する 2: CLI への依存を明示する 3: CLI の実行ファイルのパスを引数で渡して ctest に登録する]
    #   引数: [なし]
    #   戻り値: [なし]
    # }
    add_executable(kadoka_tetris_versus_autoplay_cli_tests tests_cpp/versus_autoplay_cli_test.cpp)
    add_dependencies(kadoka_tetris_versus_autoplay_cli_tests kadoka_tetris_benchmark_cli)
    add_test(
        NAME kadoka_tetris_versus_autoplay_cli_tests
        COMMAND kadoka_tetris_versus_autoplay_cli_tests $<TARGET_FILE:kadoka_tetris_benchmark_cli>
    )

    add_test(
        NAME kadoka_tetris_runtime_benchmark_smoke
        COMMAND kadoka_tetris_runtime_benchmark
            --seed 123
            --games 2
            --ticks 16
            --warmup 1
            --repeats 3
    )
endif()

# SDL2 の最小ウィンドウは、SDL2 の開発パッケージが見つかったときだけビルドする。
# 見つからない環境では既存のビルドを止めず、状態だけを表示する。
# 盤面の描画位置を計算する部分。SDL に依存しないため、SDL の有無に関係なくテストできる
add_library(kadoka_tetris_view STATIC app/view/board_layout.cpp app/view/hud_layout.cpp
    app/view/color_profile.cpp app/view/cpu_autoplay.cpp app/view/opponent_layout.cpp
    app/view/sdl_cpu_settings.cpp)
target_include_directories(kadoka_tetris_view PUBLIC app app/view)
target_link_libraries(kadoka_tetris_view PUBLIC kadoka_tetris_core kadoka_tetris_runtime)
if(BUILD_TESTING)
    kadoka_add_cpp_test(kadoka_tetris_color_profile_tests tests_cpp/color_profile_test.cpp kadoka_tetris_view)
    kadoka_add_cpp_test(kadoka_tetris_cpu_autoplay_tests tests_cpp/cpu_autoplay_test.cpp kadoka_tetris_view)
    kadoka_add_cpp_test(kadoka_tetris_opponent_layout_tests tests_cpp/opponent_layout_test.cpp kadoka_tetris_view)
    kadoka_add_cpp_test(kadoka_tetris_human_versus_integration_tests tests_cpp/human_versus_integration_test.cpp kadoka_tetris_view)
    kadoka_add_cpp_test(kadoka_tetris_human_versus_input_tests tests_cpp/human_versus_input_test.cpp kadoka_tetris_view)
    kadoka_add_cpp_test(kadoka_tetris_versus_draw_render_tests tests_cpp/versus_draw_render_test.cpp kadoka_tetris_view)
    kadoka_add_cpp_test(kadoka_tetris_versus_result_exclusive_tests tests_cpp/versus_result_exclusive_test.cpp kadoka_tetris_view)
    kadoka_add_cpp_test(kadoka_tetris_sdl_cpu_settings_tests tests_cpp/sdl_cpu_settings_test.cpp kadoka_tetris_view)
    kadoka_add_cpp_test(kadoka_tetris_human_versus_key_table_tests tests_cpp/human_versus_key_table_test.cpp kadoka_tetris_view)
    # 文書の場所をビルド用ディレクトリに依らず見つけるため、ソースルートを渡す
    target_compile_definitions(kadoka_tetris_human_versus_key_table_tests PRIVATE
        KADOKA_TEST_SOURCE_ROOT="${CMAKE_SOURCE_DIR}")
    kadoka_add_cpp_test(kadoka_tetris_tcp_startup_plan_tests tests_cpp/tcp_startup_plan_test.cpp kadoka_tetris_runtime)
    kadoka_add_cpp_test(kadoka_tetris_versus_result_json_tests tests_cpp/versus_result_json_test.cpp kadoka_tetris_runtime)
    kadoka_add_cpp_test(kadoka_tetris_versus_response_tests tests_cpp/versus_response_test.cpp kadoka_tetris_runtime)
    kadoka_add_cpp_test(kadoka_tetris_versus_draw_response_integration_tests tests_cpp/versus_draw_response_integration_test.cpp kadoka_tetris_runtime)
    kadoka_add_cpp_test(kadoka_tetris_tcp_line_too_long_integration_tests tests_cpp/tcp_line_too_long_integration_test.cpp
        kadoka_tetris_runtime kadoka_tetris_bridge Threads::Threads)
    kadoka_add_cpp_test(kadoka_tetris_mirrored_versus_tests tests_cpp/mirrored_versus_test.cpp kadoka_tetris_runtime)
    kadoka_add_cpp_test(kadoka_tetris_hud_values_draw_tests tests_cpp/hud_values_draw_test.cpp kadoka_tetris_view)
    kadoka_add_cpp_test(kadoka_tetris_hud_sdl_wiring_tests tests_cpp/hud_sdl_wiring_test.cpp kadoka_tetris_view)
    kadoka_add_cpp_test(kadoka_tetris_tcp_startup_disabled_integration_tests tests_cpp/tcp_startup_disabled_integration_test.cpp kadoka_tetris_runtime)
    kadoka_add_cpp_test(kadoka_tetris_tcp_enable_switch_integration_tests tests_cpp/tcp_enable_switch_integration_test.cpp
        kadoka_tetris_runtime kadoka_tetris_bridge Threads::Threads)
    kadoka_add_cpp_test(kadoka_tetris_tcp_multiline_integration_tests tests_cpp/tcp_multiline_integration_test.cpp
        kadoka_tetris_runtime kadoka_tetris_bridge Threads::Threads)
    kadoka_add_cpp_test(kadoka_tetris_sdl_cpu_strength_default_tests tests_cpp/sdl_cpu_strength_default_test.cpp kadoka_tetris_view)
    # 決定の文書を親ディレクトリへ辿って探すため、作業ディレクトリをリポジトリ内に置く
    set_tests_properties(kadoka_tetris_sdl_cpu_strength_default_tests PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
    kadoka_add_cpp_test(kadoka_tetris_listen_options_tests tests_cpp/listen_options_test.cpp kadoka_tetris_runtime)
    kadoka_add_cpp_test(kadoka_tetris_standard_cpu_loader_tests tests_cpp/standard_cpu_loader_test.cpp kadoka_tetris_runtime)
    kadoka_add_cpp_test(kadoka_tetris_tcp_socket_integration_tests tests_cpp/tcp_socket_integration_test.cpp
        kadoka_tetris_runtime kadoka_tetris_bridge Threads::Threads)
    # TCP の対戦結果要求の応答経路（S106 で追加）
    kadoka_add_cpp_test(kadoka_tetris_tcp_versus_response_path_tests tests_cpp/tcp_versus_response_path_test.cpp
        kadoka_tetris_runtime kadoka_tetris_bridge Threads::Threads)
endif()

# ランタイムのベンチマーク CLI の契約テスト（S47 で追加）。
add_executable(kadoka_tetris_runtime_benchmark_cli_test tests_cpp/runtime_benchmark_cli_test.cpp)
target_link_libraries(kadoka_tetris_runtime_benchmark_cli_test PRIVATE kadoka_tetris_runtime)
add_test(NAME kadoka_tetris_runtime_benchmark_cli_tests
    COMMAND kadoka_tetris_runtime_benchmark_cli_test $<TARGET_FILE:kadoka_tetris_runtime_benchmark>)

find_package(Threads REQUIRED)
find_package(SDL2 QUIET)
if(SDL2_FOUND)
    add_executable(kadoka_tetris_sdl_app app/sdl/main_sdl.cpp)
    # Windows 向けの DLL 配置（Linux では何もしない。S56）。
    include(cmake/windows_runtime_copy.cmake)
    include(cmake/windows_socket.cmake)
    kadoka_copy_sdl2_runtime(kadoka_tetris_sdl_app)
    target_link_libraries(kadoka_tetris_sdl_app PRIVATE SDL2::SDL2 kadoka_tetris_view kadoka_tetris_runtime)
    target_compile_features(kadoka_tetris_sdl_app PRIVATE cxx_std_20)
    message(STATUS "kadoka_tetris_sdl_app: SDL2 を検出したためビルドします")
    if(BUILD_TESTING)
        # ダミードライバで描画せずにウィンドウを開き、3 フレームで終了することを確かめる。
        add_test(NAME kadoka_tetris_sdl_app_smoke COMMAND kadoka_tetris_sdl_app --frames 3)
        set_tests_properties(kadoka_tetris_sdl_app_smoke PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy")
        # {
        #   責務: [--versus の --max-pieces の煙テストを ctest に登録する（有効値は終了コード 0、不正値は終了コード 2）]
        #   処理: [1: テスト実行ファイルを定義する 2: SDL アプリへの依存を明示する 3: アプリのパスと mode を渡して2件を登録する]
        #   引数: [なし]
        #   戻り値: [なし]
        # }
        add_executable(kadoka_tetris_sdl_max_pieces_smoke_tests tests_cpp/sdl_max_pieces_smoke_test.cpp)
        add_dependencies(kadoka_tetris_sdl_max_pieces_smoke_tests kadoka_tetris_sdl_app)
        add_test(NAME kadoka_tetris_sdl_max_pieces_valid_smoke
                 COMMAND kadoka_tetris_sdl_max_pieces_smoke_tests $<TARGET_FILE:kadoka_tetris_sdl_app> valid)
        add_test(NAME kadoka_tetris_sdl_max_pieces_invalid_smoke
                 COMMAND kadoka_tetris_sdl_max_pieces_smoke_tests $<TARGET_FILE:kadoka_tetris_sdl_app> invalid)
        set_tests_properties(kadoka_tetris_sdl_max_pieces_valid_smoke kadoka_tetris_sdl_max_pieces_invalid_smoke
                             PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy")
        # {
        #   責務: [--versus の勝者・DRAW の煙テストを ctest に登録する（勝者の対戦と引き分けの対戦を、各1件ずつ終了コード 0 で確かめる）]
        #   処理: [1: テスト実行ファイルを定義する 2: SDL アプリへの依存を明示する 3: アプリのパスと mode を渡して2件を登録し、dummy ドライバを設定する]
        #   引数: [なし]
        #   戻り値: [なし]
        # }
        add_executable(kadoka_tetris_sdl_versus_result_smoke_tests tests_cpp/sdl_versus_result_smoke_test.cpp)
        add_dependencies(kadoka_tetris_sdl_versus_result_smoke_tests kadoka_tetris_sdl_app)
        add_test(NAME kadoka_tetris_sdl_versus_winner_smoke
                 COMMAND kadoka_tetris_sdl_versus_result_smoke_tests $<TARGET_FILE:kadoka_tetris_sdl_app> winner)
        add_test(NAME kadoka_tetris_sdl_versus_draw_smoke
                 COMMAND kadoka_tetris_sdl_versus_result_smoke_tests $<TARGET_FILE:kadoka_tetris_sdl_app> draw)
        set_tests_properties(kadoka_tetris_sdl_versus_winner_smoke kadoka_tetris_sdl_versus_draw_smoke
                             PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy")
    endif()
else()
    message(STATUS "kadoka_tetris_sdl_app: SDL2 が見つからないためスキップします")
endif()
