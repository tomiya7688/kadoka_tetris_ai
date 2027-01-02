# C++移行の残作業

## 要約

- 目的: Issue #20（ゲーム本体のC++移行）と Issue #36（authoritative core の C++ 移行）の残作業を、旧 Python 版（`src/tetris/`）と C++ 版（`core/`、`runtime/`、`app/`）の差分から洗い出す。
- 状態: 提案
- 最終確認日: 2026-12-26
- 親ページ: [../README.md](../README.md)
- 関連: [../cpp-core-migration.md](../cpp-core-migration.md)、[CPU移植範囲.md](CPU移植範囲.md)、[配布入口の切替計画.md](配布入口の切替計画.md)、[TETRIO準拠ルール.md](TETRIO準拠ルール.md)、[JSONL_TCP待ち受け.md](JSONL_TCP待ち受け.md)、[SDL2画面設計.md](SDL2画面設計.md)

本書の範囲は、ゲームの規則（盤面、ピース、重力、消去、攻撃、対戦、得点、CPU、設定、入力、描画）と、その周辺（観測、JSONL API、ベンチマーク、配布）です。対象外は、学習データの生成や研究用ツールの内部実装です。

判定は、コードの有無と既存の設計書の記述に基づきます。C++ 版の挙動を実行して確かめたものではありません。判断できない項目は「未確認」と書きます。

## 要約（結果）

- 項目数: 57 件。内訳は完了 23 件、部分 21 件、未着手 9 件、未確認 4 件です（「件数」の節を参照）。
- 完了は多くが盤面・ピース・消去・HOLD・対戦セッションの規則です。C++ 版に同等の実装があり、Python 版との対応が取れています。
- 部分は、重力・ロック待ち、単独モードの得点とレベル、TETR.IO 準拠の攻撃、CPU の制御への接続、入力と描画（1 人分だけ）、JSONL の受け口、ベンチマークです。
- 未着手は、相殺とおじゃまのキュー、対戦の入力と描画、JSONL の TCP 待ち受け、配布の切替、旧 Python core の撤去などです。外部 AI プロセスの接続は、必要な範囲が未確認です。
- 最優先は、重力とロック待ちの規則の確定、攻撃量の TETR.IO 準拠、対戦の観測です。後続の CPU・対戦 UI・配布がこれらに依存します。

## 状態の定義

| 状態 | 意味 |
|------|------|
| 完了 | 旧 Python 版と同じ規則が C++ 版にあり、関連するテストがあるか、設計書で完了と記録されている |
| 部分 | C++ 版の一部だけがある。または C++ 版にあるが、接続・仕様・出典のいずれかが未完了 |
| 未着手 | C++ 版に対応する実装が無い |
| 未確認 | 必要性や対応関係をコードと設計書から判断できない |

## 機能別の対応

### 盤面・ピース

| ID | 機能名 | Python 版の場所 | C++ 版の対応 | 状態 | 備考 |
|----|--------|----------------|--------------|------|------|
| R01 | 盤面（占有、配置判定、寸法） | `src/tetris/core/board.py` | `core/include/kadoka/tetris/board.hpp`、`board_occupancy.hpp`、`placement_rules.hpp` | 完了 | 隠し行と y 座標の原点の扱いに差がある（[CPU移植範囲.md](CPU移植範囲.md) の注意点） |
| R02 | テトロミノの形状 | `src/tetris/core/tetromino.py` | `core/include/kadoka/tetris/tetromino.hpp` | 完了 | |
| R03 | 7-bag（乱数列） | `src/tetris/core/bag.py` | `seven_bag.hpp`、`random_stream.hpp` | 完了 | 同じ seed でも列は Python と異なる。これは意図した差で、C++ が基準になる |
| R04 | 操作中のミノと回転の正規化 | `src/tetris/core/active_piece.py` | `core/include/kadoka/tetris/active_piece.hpp` | 完了 | |
| R05 | 移動・回転・キック（-1, +1, -2, +2） | `src/tetris/core/game_state.py`（`move`、`rotate`） | `core/include/kadoka/tetris/game_state.hpp`（`rotate`） | 完了 | CPU の探索で使うキック順との一致は未確認（R38 の備考） |
| R06 | 出現（spawn）とゲームオーバー判定 | `src/tetris/core/game_state.py`（`spawn`） | `core/src/game_state.cpp`（`spawn`） | 完了 | TETR.IO の exact spawn は未対応（[TETRIO準拠ルール.md](TETRIO準拠ルール.md)） |
| R07 | ハードドロップとソフトドロップ | `src/tetris/core/game_state.py`（`hard_drop`、`move(0, 1)`） | `core/include/kadoka/tetris/game_state.hpp` | 完了 | |
| R08 | ロックと行消去 | `src/tetris/core/game_state.py`（`lock`）、`board.py`（`clear_full_rows`） | `core/include/kadoka/tetris/placement_clear.hpp`、`game_state.hpp` | 完了 | |
| R09 | HOLD（1 回制限と入れ替え） | `src/tetris/core/game_state.py`（`hold_piece`） | `core/include/kadoka/tetris/game_state.hpp`（`hold_piece`）、`runtime/include/kadoka/tetris/runtime/observation.hpp` | 完了 | Python との一致の範囲で完了。IHS・IRS は TETR.IO 準拠の未対応項目（R22 と合わせて扱う） |
| R10 | NEXT キュー（生成と取得） | `src/tetris/core/game_state.py`（`next_count`、`_next_queue`） | `game_state.hpp`（`next_pieces`）、`app/sdl/main_sdl.cpp` | 部分 | 観測は複数の NEXT を返せない（[../開発予定.md](../開発予定.md) の NEXT 行）。SDL 表示は先頭 1 個だけ |

### 重力・時間

| ID | 機能名 | Python 版の場所 | C++ 版の対応 | 状態 | 備考 |
|----|--------|----------------|--------------|------|------|
| R11 | 自然落下（重力） | 無し（`src/tetris/application/tick_engine.py` に自然落下は無い） | `core/include/kadoka/tetris/gravity_policy.hpp`、`runtime/include/kadoka/tetris/runtime/headless_runtime.hpp`（`RuntimeGravityOptions`） | 部分 | Python 版に重力の規則が無いため、Python との一致は「レベルで変化しない」（どちらも無し）の 1 件だけ。間隔 30 tick・ロック遅延 30 tick・リセット上限 15 回は仕様の仮置きを採用し、仕様どおりの規則を `tests_cpp/gravity_policy_test.cpp` で固定した。出典は未確認。比較と差分は下の「R11 重力の規則の比較」節に記録。仕様 [重力とロック待ち.md](重力とロック待ち.md) は提案 |
| R12 | ロック待ち（接地後の自動ロック） | 無し | `gravity_policy.hpp` | 部分 | lock reset は実装済み（`core/src/gravity_policy.cpp`）。接地中に位置または向きが変わると、ロック待ちを0に戻す。1ミノあたりのリセットは上限15回で、上限後は戻らず、15回目のリセットから lock_delay_ticks 経過でロックする。上限15回と TETR.IO 準拠の出典は未確認。SDL 版の既定値 30 tick は仕様の既定値に従う |
| R13 | tick の進行とコマンドの順序 | `src/tetris/application/tick_engine.py`、`input_router.py`、`command.py` | `runtime/include/kadoka/tetris/runtime/headless_runtime.hpp`（`SemanticCommand`、`advance`） | 完了 | 過去 tick・重複コマンドの拒否条件の一致は未確認 |

### 得点・レベル

| ID | 機能名 | Python 版の場所 | C++ 版の対応 | 状態 | 備考 |
|----|--------|----------------|--------------|------|------|
| R14 | 消去の集計（ライン数、コンボ、B2B） | `src/tetris/core/game_state.py`（`lines`、`combo`、`back_to_back_active`） | `game_state.hpp`（`lines`、`combo`、`back_to_back`） | 完了 | |
| R15 | 単独モードの得点 | 無し（`src/tetris/adapters/pygame_app.py` に得点は無い） | `core/include/kadoka/tetris/solo_score.hpp`、`app/sdl/main_sdl.cpp` | 部分 | 規則は [単独モード得点.md](単独モード得点.md) で提案段階。Python に基準が無い |
| R16 | 単独モードのレベル | 無し | `core/include/kadoka/tetris/solo_level.hpp` | 部分 | 式 `level = 1 + lines / 10` は仮定で未検証（[単独レベル.md](単独レベル.md)）。HUD のレベルは [配布入口の切替計画.md](配布入口の切替計画.md) で未完了と記録されるが、SDL 版は値を描く（R48 の備考） |

### 攻撃・対戦

| ID | 機能名 | Python 版の場所 | C++ 版の対応 | 状態 | 備考 |
|----|--------|----------------|--------------|------|------|
| R17 | 攻撃量の式（消去、コンボ、B2B、T-Spin、PC） | `src/tetris/application/attack.py`（`attack_for_event`）、`src/tetris/core/combat_rules.py`（`attack_for_clear`） | `core/include/kadoka/tetris/attack_rules.hpp`（`attack_for_clear`） | 完了 | Python と同じ式。`attack_rules_test` で確認 |
| R18 | 攻撃量の TETR.IO 準拠 | 同上 | 同上 | 部分 | Spin・Mini・All Clear・Multiplier・B2B charging が未対応（[TETRIO準拠ルール.md](TETRIO準拠ルール.md)、[対戦攻撃ルール.md](対戦攻撃ルール.md)）。基礎値は仮の値で未検証 |
| R19 | 相殺（数量の相殺） | `src/tetris/application/attack.py`（`cancel_attack`） | `attack_rules.hpp`（`cancel_attack`）、`core/src/versus_session.cpp` | 完了 | Python と同じ数量の相殺 |
| R20 | 相殺のキューとタイミング | 無し（Python も数量だけ） | 無し | 未着手 | TETR.IO 準拠の queue、packet、タイミングが必要（[TETRIO準拠ルール.md](TETRIO準拠ルール.md)） |
| R21 | おじゃま行の挿入（穴の位置、オーバーフロー） | `src/tetris/core/board.py`（`add_garbage`）、`src/tetris/application/versus.py`（`_garbage_rng`） | `core/src/board.cpp`（`add_garbage`）、`core/src/versus_session.cpp`（`apply_pending_garbage`） | 完了 | 乱数列は Python と異なる（C++ が基準） |
| R22 | おじゃまのキュー、遅延、messiness、識別 | 無し | 無し | 未着手 | TETR.IO 準拠の項目（[TETRIO準拠ルール.md](TETRIO準拠ルール.md)） |
| R23 | 対戦セッション（tick 進行、結果集計、敗北判定） | `src/tetris/application/versus.py`（`VersusSession`、`PlayerResult`） | `core/include/kadoka/tetris/versus_session.hpp` | 完了 | 集計項目（攻撃、受け取り、消去、T-Spin、PC、最大コンボ、defeated）は Python と同じ |
| R24 | 対戦の観測（相手の盤面、妨害の状況） | `src/tetris/observation/versus_player_observation.py`、`visible_versus_observer.py` | `runtime/include/kadoka/tetris/runtime/observation.hpp`（`VersusPlayerObservation`、`observe_versus`） | 完了 | 視点ごとに自分と相手の公開観測と両者のおじゃまゲージを返す。`tests_cpp/observation_test.cpp` で確認。ベンチマークは妨害と相手の状況を 0 として扱っている（R52） |

### 観測・API・AI

| ID | 機能名 | Python 版の場所 | C++ 版の対応 | 状態 | 備考 |
|----|--------|----------------|--------------|------|------|
| R25 | プレイヤー観測（可視盤面、操作中のミノ、HOLD） | `src/tetris/observation/player_observation.py`、`visible_player_observer.py` | `runtime/include/kadoka/tetris/runtime/observation.hpp`、`runtime/src/observation.cpp`、C ABI の `kt_observe` | 完了 | bag と RNG を含まない。複数 NEXT は R10 |
| R26 | 学習用の C ABI 経由の橋渡し | `src/tetris/learning/native_runtime.py`、`_native_observation.py`、`_native_proposal.py` | `runtime/src/c_api.cpp`（`kt_create`、`kt_observe`、`kt_submit_many`、`kt_advance`） | 完了 | Python の学習側は既に C++ 版を呼んでいる |
| R27 | JSONL の要求の解析と投入 | `src/tetris/adapters/jsonl.py`、`jsonl_api_handler.py` | `runtime/src/jsonl_request.cpp`、`runtime/src/jsonl_dispatch.cpp`、C ABI の `kt_submit_jsonl_line` | 部分 | 1 行の解析と投入は完了。応答の形式の一致は未確認 |
| R28 | JSONL の TCP 待ち受け（127.0.0.1、受信キュー、エラー応答） | `src/tetris/adapters/jsonl_api_server.py` | 無し | 未着手 | 設計は [JSONL_TCP待ち受け.md](JSONL_TCP待ち受け.md)（提案） |
| R29 | 外部 AI プロセスの接続 | `src/tetris/application/ai_backend.py`（`PersistentProcessAIBackend`、`AIProposal`） | 無し | 未確認 | AI backend 境界は [../cpp-core-migration.md](../cpp-core-migration.md) で未完了とされる。必要な範囲は未確認 |

### CPU

| ID | 機能名 | Python 版の場所 | C++ 版の対応 | 状態 | 備考 |
|----|--------|----------------|--------------|------|------|
| R30 | 盤面評価（列高、穴、被覆、凹凸、消去） | `src/tetris/cpu/visible_board_evaluator.py` | `core/include/kadoka/tetris/board_evaluator.hpp`、`board_scoring.hpp` | 完了 | 段階 1。重みは `standard_cpu.json` から読める（[CPU移植範囲.md](CPU移植範囲.md)） |
| R31 | 到達可能な配置の列挙（BFS、横移動、回転キック） | `src/tetris/cpu/visible_placement_planner.py` | `core/include/kadoka/tetris/reachable_placement.hpp`、`cpu_reachable_search.hpp`、`placement_search.hpp` | 完了 | 7 種 × 40 盤面で旧版の最終セル集合と一致（`reachable_golden_test`） |
| R32 | 先読み（2 手、depth 1〜3） | `src/tetris/cpu/visible_placement_planner.py` | `core/include/kadoka/tetris/lookahead_search.hpp` | 部分 | 候補集合は旧版と一致する想定だが、確認の範囲は未確認 |
| R33 | T-Spin 準備度 | `src/tetris/cpu/visible_t_spin_readiness.py`、`visible_t_spin_ready_planner.py` | `core/include/kadoka/tetris/tspin_readiness.hpp`（`best_attack`）、`combat_rules.hpp`（`is_t_spin_placement`） | 部分 | 判定と最良値は実装済み。CPU の制御への接続は未実装（[CPU移植範囲.md](CPU移植範囲.md)） |
| R34 | パーフェクトクリア準備度 | `src/tetris/cpu/visible_perfect_clear_readiness.py`、`visible_perfect_clear_ready_planner.py` | `core/include/kadoka/tetris/perfect_clear_readiness.hpp` | 部分 | 盤面判定は実装済み。CPU の制御への接続は未実装 |
| R35 | 攻撃量を加点する配置選択 | `src/tetris/cpu/visible_attack_placement_planner.py` | `core/include/kadoka/tetris/attack_planner.hpp`、`attack_context.hpp` | 部分 | 攻撃量の算出は実装済み。旧版のコンボと B2B の扱いとの差は未確認 |
| R36 | 攻守の切替（閾値 4 つ、モードの重み） | `src/tetris/cpu/versus_standard_cpu_strategy.py` | `core/include/kadoka/tetris/versus_mode.hpp`（`select_versus_mode`、`mode_weights`） | 部分 | 純関数は実装済み。対戦の CPU への接続は未確認 |
| R37 | CPU の制御入口（観測から決定、操作列） | `src/tetris/cpu/visible_cpu_controller.py`、`visible_versus_cpu_controller.py` | `core/include/kadoka/tetris/cpu_controller.hpp`（`decide_cpu`、`decide_cpu_with_hold`）、`runtime/include/kadoka/tetris/runtime/cpu_action_runner.hpp` | 部分 | 1 手の決定は実装済み。SDL 版は作業ツリーに未コミットの `--cpu` 経路（`app/view/cpu_autoplay.cpp`）があり、コミット後に確認が必要。旧版との操作列の一致は未確認 |
| R38 | CPU の操作列、行動間隔、冷却 | `src/tetris/cpu/standard_cpu_strategy.py` | `runtime/src/cpu_action_runner.cpp`（`placement_to_actions`）、`core/include/kadoka/tetris/search_profile.hpp` | 部分 | 行動間隔は実装済み。冷却（cooldown）と旧版の操作列の一致は未確認。回転は時計回りのみ |
| R39 | CPU の Hold 判断 | `src/tetris/ai/monte_carlo_planner.py`（`MonteCarloPlanner.choose`）、`src/tetris/cpu/visible_placement_planner.py`（`_root_options`、`choose`）。対応と差分は下の「R39 の対応表」 | `cpu_controller.hpp`（`decide_cpu_with_hold`） | 部分 | 判断の仕様は [CPU_Hold判断.md](CPU_Hold判断.md)（提案）。ベンチマーク実行部は Hold を扱わない（`benchmark_runner.cpp` が例外を投げる） |
| R40 | 標準 CPU の設定（重み、強さ、JSON 読込） | `src/tetris/cpu/standard_cpu_config.py`、`standard_cpu_profile.py` | `runtime/include/kadoka/tetris/runtime/cpu_config.hpp`、`cpu_weights.hpp`、`core/include/kadoka/tetris/search_profile.hpp` | 完了 | 探索の深さは easy 1 手、normal 2 手、hard 3 手 |
| R41 | AI 実験の評価と計画（heuristic、kadoka 評価、preference、planner） | `src/tetris/ai/heuristic.py`、`kadoka_evaluator.py`、`kadoka_preference.py`、`planner.py` | 無し | 未確認 | 移植の要否は未確認。研究用として Python に残す可能性がある |
| R42 | モンテカルロ探索 | `src/tetris/ai/monte_carlo_planner.py` | 無し | 部分 | 仕様は [モンテカルロ探索.md](モンテカルロ探索.md)（提案） |

#### R39 の対応表

旧版の Hold 候補（`MonteCarloPlanner.choose` と `VisiblePlacementPlanner` の `_root_options`、`choose`）と、C++ の `decide_cpu_with_hold`（`core/src/cpu_controller.cpp`）を同じ入力で比べた結果です。「差分なし」は候補の作り方と比較の規則が一致することを示し、「未確認」は読んだだけでは一致を判断できない項目を示します。C++ の `decide_cpu`（6 引数、7 引数）は `HoldContext{}` で `decide_cpu_with_hold` へ委譲するため、Hold は選ばれません。

| 項目 | 旧版（Python） | C++ 版 | 差分 |
|---|---|---|---|
| Hold 候補の生成 | `_root_options`。保有ありは保有のミノ、保有なしは `next[0]` を使い、保有ありは全 NEXT を、保有なしは `next[1:]` を先読みにする | `decide_cpu_with_hold`。保有ありは `held`、保有なしは `next.front()` を使い、先読みは同じ範囲にする | 差分なし |
| 現在と入れ替え後の比較 | 現在のミノを先に評価し、入れ替え後は `score > best` の時だけ採用する（同点は現在） | `swapped_placement->score > decision.placement->score` の時だけ `hold` を真にする（同点は現在） | 差分なし |
| 評価の方法 | 即時評価に、乱数ロールアウトの平均を割引 0.5 で加える（ロールアウト 8 回を既定とする） | `choose_placement` の探索の深さに応じた先読み評価 | 差分あり（評価の方法が違う。旧版はモンテカルロ、C++ は探索の深さによる先読み） |
| 攻守モードの重み | 無し。`VisibleBoardEvaluator` の固定の評価を使う | `select_versus_mode` と `scale_board_weights` で決めた重みを、現在と入れ替え後の両方に使う | 差分あり（C++ だけ攻守モードの重みを使う。旧版は攻守モードを持たない） |
| ホールド可否 | 判定しない。保有が空でも `next[0]` の Hold 候補を常に作る | `HoldContext.can_hold` が偽なら Hold しない | 差分あり（旧版は可否を判定しない）。判断: 仕様として残す（理由: [TETR.IO準拠ルール](TETRIO準拠ルール.md) の Hold「1 piece、1 placementにつき1回」に合わせ、C++ の `can_hold` 判定は変えない。旧版の欠落は旧版側の差） |
| 強さによる抑止 | 無し（強さの段階を持たない） | `CpuStrength::Easy` では Hold しない（保守的な既定） | 差分あり（旧版は強さに関係なく Hold 候補を使う） |
| 現在のミノに配置が無い時 | 現在の候補が無くても、Hold 候補に配置があれば選ぶ | 現在の配置が無ければ Hold しない | 差分あり（旧版は Hold 候補を選べる。C++ は選ばない） |
| 置ける候補が無い時 | `ValueError('no legal visible placement')` を送出する | 空の `placement` を返し、例外を送出しない | 差分あり（例外の有無が違う） |
| 入力の欠落 | `current_piece` が None なら `ValueError('current piece is not visible')` | 現在のミノは引数として必須で、欠落の概念が無い | 差分あり（旧版は観測の欠落を例外にする） |
| 乱数 | `random.Random(seed)` を使い、同じ seed で再現する | 乱数を使わない純関数 | 差分あり（旧版は seed 付きの乱数を使う） |
| 決定の表現 | Hold の時は操作列の先頭に `'hold'` を付け、`used_hold` を真にする | `CpuDecision.hold` を真にし、`placement` は入れ替え後のミノの配置にする | 差分あり（表現が違う。操作列への変換は R38 の `placement_to_actions` 側で未確認） |
| 先読みの長さ | 可視の NEXT を最大 3 手（`max_visible_future`）まで使う | 探索の深さの先読みに使う。使う長さは未確認 | 未確認 |

差分の件数は、差分あり 9 件、差分なし 2 件、未確認 1 件です。

### 入力・描画・設定

| ID | 機能名 | Python 版の場所 | C++ 版の対応 | 状態 | 備考 |
|----|--------|----------------|--------------|------|------|
| R43 | キー割当の設定（`input.json`、既定値、検証） | `src/tetris/input_config.py`、`src/tetris/adapters/keyboard_bindings.py` | `runtime/include/kadoka/tetris/runtime/input_config.hpp`、`input_file_loader.hpp`、`input_bindings.hpp` | 完了 | 既定値は 2 人分（14 件）。[配布入口の切替計画.md](配布入口の切替計画.md) で完了 |
| R44 | キーボード入力（イベントの取得と操作への変換） | `src/tetris/adapters/keyboard.py`、`pygame_app.py`（`_submit_keyboard_events`） | `app/sdl/main_sdl.cpp`（`SDL_KEYDOWN`） | 部分 | player 0 だけを受け付ける。P キーで一時停止と再開 |
| R45 | 対戦の入力（2 人分の割当と送信） | `src/tetris/adapters/pygame_versus_app.py`、`keyboard_bindings.py`（player 1） | 無し | 部分 | C++ 版に対戦の入力経路が無い |
| R46 | 盤面と操作中のミノの描画 | `src/tetris/adapters/pygame_view.py` | `app/view/board_layout.hpp`、`board_layout.cpp`、`app/sdl/main_sdl.cpp` | 部分 | 最小ウィンドウ。隠し行は描かない |
| R47 | HOLD と NEXT の表示 | `src/tetris/adapters/pygame_view.py`（`HOLD`、`NEXT`） | `app/view/hud_layout.cpp`（NEXT は先頭 1 個だけ、HOLD は無し） | 部分 | HOLD の表示が無い。NEXT は R10 と同じ制限 |
| R48 | 得点、残ライン、レベルの HUD | 無し | `app/sdl/main_sdl.cpp`、`app/view/hud_layout.cpp` | 部分 | SDL 版は値を描く。一方で [配布入口の切替計画.md](配布入口の切替計画.md) はレベルの HUD を未完了と記録しており、食い違いは未確認 |
| R49 | 対戦画面（2 人分の盤面、HOLD、攻撃表示） | `src/tetris/adapters/pygame_versus_view.py`、`pygame_versus_app.py` | 無し | 部分 | R24 は完了済み。R45 に依存 |
| R50 | CLI 引数（対戦、CPU、API、ベンチマークの指定） | `src/tetris/main.py`（`build_parser`） | `app/sdl/main_sdl.cpp`（`--frames` のみ）、`app/benchmark/main_benchmark.cpp`（`--strength` など） | 部分 | 旧版の指定の大半は C++ 版に無い |
| R51 | 保存先とデータの解決（UserData） | `src/tetris/runtime_paths.py`（`ensure_user_data`） | `runtime/include/kadoka/tetris/runtime/data_paths.hpp`、`runtime/src/data_paths.cpp`、`config_file.hpp` | 完了 | [配布入口の切替計画.md](配布入口の切替計画.md) で完了 |

### ベンチマーク・配布

| ID | 機能名 | Python 版の場所 | C++ 版の対応 | 状態 | 備考 |
|----|--------|----------------|--------------|------|------|
| R52 | 1 ゲームの実行と指標（CPU 同士） | `src/tetris/benchmark/standard_cpu_benchmark.py`、`result.py`、`board_metrics.py` | `runtime/include/kadoka/tetris/runtime/benchmark_runner.hpp`、`runtime/src/benchmark_runner.cpp`、`core/include/kadoka/tetris/benchmark_metrics.hpp`、`app/benchmark/main_benchmark.cpp` | 部分 | Hold、妨害、相手の状況は未対応。未計測の項目は 0 として出力される |
| R53 | CPU の強さ比較（全強さ）と重みの sweep | `src/tetris/benchmark/standard_cpu_comparison.py`、`standard_cpu_weight_sweep.py` | 無し（CLI は `--strength` の単独実行） | 未着手 | |
| R54 | 対戦ベンチマーク（mirrored 対戦） | `src/tetris/benchmark/standard_cpu_versus_benchmark.py`、`versus_result.py` | `runtime/src/benchmark_runner.cpp`（対戦の扱いは未確認） | 部分 | C++ 版の対戦ベンチの有無と指標は未確認 |
| R55 | ランタイム橋のベンチマーク | `src/tetris/benchmark/runtime_bridge_benchmark.py` | CMake の `kadoka_tetris_runtime_benchmark` | 部分 | 計測項目の対応は [R55 節](#r55-ランタイム橋のベンチマークの計測項目) の表を参照（差分あり 12 件） |
| R56 | 配布の入口（PyInstaller から C++ のビルドへ） | `build.bat`（PyInstaller）、`src/tetris/main.py` | CMake。`kadoka_tetris_sdl_app` は SDL2 が見つかった時だけビルドされる（`CMakeLists.txt`） | 未着手 | 配布はまだ旧 Python 版のまま（[配布入口の切替計画.md](配布入口の切替計画.md)） |
| R57 | 旧 Python core の撤去（runtime 責務から外す） | `src/tetris/core/`、`src/tetris/application/` など | 無し | 未着手 | 段階 7。最後に行う。学習とツールの用途は残す（[../cpp-core-migration.md](../cpp-core-migration.md)） |

## 件数

| 状態 | 件数 |
|------|------|
| 完了 | 23 |
| 部分 | 26 |
| 未着手 | 6 |
| 未確認 | 2 |
| 合計 | 57 |

## 残作業の優先順（依存元が先）

状態が完了以外の項目を、依存元が先になる順に並べます。同じ段の中は、先に着手できるものから順に扱います。

1. R11 重力の規則の確定（落下間隔の出典と検証）。対戦の時間や CPU の評価に影響する。
2. R12 ロック待ちと lock reset の確定。
3. R10 NEXT キューの複数観測（R25、R47、R49 の前提）。
4. R18 攻撃量の TETR.IO 準拠（Spin、Mini、Multiplier、B2B charging）。R17 の式を置き換える。
5. R20 相殺のキューとタイミング、R22 おじゃまのキュー、遅延、messiness。
6. R24 対戦の観測は完了（`observe_versus`）。R26 の橋と R37 の CPU、R49 がこの前提を使う。
7. R15、R16 単独モードの得点とレベルの出典確認。R48 の HUD が依存する。
8. R33、R34 の T-Spin と PC の準備度を CPU に接続する。R35 の攻撃加点の選択も同時に扱う。
9. R36 攻守の切替の接続。R24 は完了済み。
10. R37 CPU の制御入口の接続（作業ツリーの `--cpu` 経路の確定を含む）。R32 と R38 の旧版との一致確認も含む。
11. R39 CPU の Hold 判断の接続。R09 の TETR.IO 準拠（IHS、IRS）と合わせて扱う。
12. R52、R53、R54、R55 ベンチマーク（Hold、妨害、未計測項目、強さ比較、sweep）。R37 と R18 に依存する。
13. R27 JSONL の応答形式の確認、R28 JSONL の TCP 待ち受け。R25 に依存する。
14. R29 外部 AI プロセスの接続。R28 に依存する。
15. R44 入力、R45 対戦の入力、R46、R47 描画、R48 HUD、R49 対戦画面。R23、R24 に依存する。
16. R50 CLI 引数の対応。R28、R52 に依存する。
17. R41、R42 AI 実験の移植の要否の判断と、モンテカルロ探索の移植。研究の優先度に依存する。
18. R56 配布の入口の切替。上の項目のうち利用者向けのものに依存する。
19. R57 旧 Python core の撤去。最後に行う。

## R11 重力の規則の比較

- 比較日: 2026-12-24。比較対象は Python 版（`src/tetris/`）の tick 処理と、C++ 版の `GravityPolicy`（既定値は間隔 30、ロック遅延 30、リセット上限 15）。
- 結論: Python 版には重力もロック待ちも無いため、Python との一致は、レベルで変化しないこと（どちらも無し）の 1 件だけである。C++ 版の規則は仕様 [重力とロック待ち.md](重力とロック待ち.md) に対して固定し、差分は Python 側に規則が無い項目として記録する。
- Python 版の確認範囲: `src/tetris/application/tick_engine.py` は入力コマンドを適用するだけで、自然落下・接地判定・ロック待ちを持たない。`src/tetris/core/game_state.py` は `move`・`hard_drop`・`lock` を持つが、時間経過で動かす処理は無い。

### 規則の表

| 規則 | Python 版 | C++ 版 | 判定 | 判断（どちらが正か、理由） |
|------|-----------|--------|------|----------------------------|
| 落下間隔 | 無し | 既定 30 tick（1 以上） | 差分 | C++ の 30 を仮置きとして採用する。Python に基準が無く、仕様が仮置きと明記し、配布計画が現行の 30 tick 固定値を前提にしているため |
| ロック遅延 | 無し | 既定 30 tick（1 以上） | 差分 | 上と同じ理由で C++ の 30 を仮置きとして採用する |
| リセット上限 | 無し | 既定 15 回 | 差分 | Python に基準が無く、仕様の仮置きに従い C++ の 15 を採用する |
| 接地中は重力カウンタを進めない | 無し | 進めない | 差分 | 仕様の「接地中は重力を数えない」に従う。Python に規則が無いため C++ を採用する |
| 接地中の移動・回転だけリセットする | 無し | 接地中だけリセットする | 差分 | 仕様の「接地中の操作でリセット」に従う。Python に規則が無いため C++ を採用する |
| 新しいミノで待ち状態を初期化する | 無し | カウンタとリセット回数を 0 に戻す | 差分 | 仕様の「新しいミノでリセット回数を 0 に戻す」に従う。Python に規則が無いため C++ を採用する |
| レベルによる落下速度の変化 | 無し（[単独レベル.md](単独レベル.md) は「落下速度は未実装」と記録） | 無し（引数に level は無い） | 一致 | どちらも変化しない。実行時の性質ではなく構造の性質のため、テストでは固定せず、この表で記録する |

### 既定値の出典

確認日は 2026-12-25 です。一次資料（公式の Guideline 文書）は直接取得できなかったため、コミュニティの資料で確かめました。時間は 1 tick を 1/60 秒（60 FPS）と仮定して換算しています。60 FPS の時間単位は [Tetris Guideline（tetris.wiki）](https://tetris.wiki/Tetris_Guideline) の記述（120Hz / 60FPS）に従いました。

| 既定値 | C++ 版の既定 | 確かめた資料と値 | 判定 | 採用と理由 |
|--------|--------------|------------------|------|------------|
| ロック遅延 | 30 tick（0.5 秒） | Guideline は 0.5 秒（[tetris.wiki](https://tetris.wiki/Tetris_Guideline)）。TETR.IO は既定 500 ms で、接地・移動・回転・出現でリセットされる（[TETR.IO Wiki](https://tetrio.wiki.gg/wiki/Gravity)） | 一致（2 件） | C++ の 30 を維持する。2 つの資料と一致するため |
| リセット上限 | 15 回 | Guideline は移動・回転のリセットを 15 回までとする（[tetris.wiki](https://tetris.wiki/Tetris_Guideline)）。TETR.IO Wiki の Mechanics（[TETR.IO Wiki](https://tetrio.wiki.gg/wiki/Mechanics)、2026-12-27 確認）は、ロック遅延を出現・移動・回転でリセットすると書くが、回数の上限は書いていない（上限が無いとも書いていない） | 一致（Guideline）。TETR.IO は未確認（上限の記載なし） | C++ の 15 を維持する。Guideline と一致する。TETR.IO の上限は、2026-12-27 に探した資料では確定できなかったため未確認のまま |
| 落下間隔 | 30 tick（0.5 秒/行） | Guideline は落下速度がレベルで決まる。レベル 1 は 1/60 G（約 60 tick/行）、レベル 4 は 0.035256 G（約 28.4 tick/行）（[Hard Drop Wiki の Tetris Worlds 節](https://harddrop.com/wiki/Tetris_Worlds)）。TETR.IO は単位が G（1G = 1 tick に 1 行）と記載するが、既定の G 値は記載が無い（[TETR.IO Wiki の Mechanics](https://tetrio.wiki.gg/wiki/Mechanics)、2026-12-27 確認。Gravity のページは Mechanics へ転送される）。Custom 節も既定を「Marathon 相当」とだけ書き、数値は無い | 不一致（Guideline のレベル 1 と一致しない）。TETR.IO は未確認（既定の G 値の資料なし） | C++ の 30 を維持する。Guideline は速度がレベルで決まり、レベルを持たない C++ 版に単一の既定値として合わせる根拠が無いため。30 tick はレベル 3 と 4 の間に当たる。レベルを導入する時に決め直す |

- 確かめた値: 3 件（ロック遅延、リセット上限、落下間隔）。一致は 2 件（ロック遅延の 2 資料、リセット上限の Guideline）、不一致は 1 件（落下間隔）。
- 未確認: 2 件（TETR.IO の落下間隔の数値、TETR.IO のリセット上限）。
- 2026-12-27 の再調査: 確定できた項目は 0 件で、2 件とも未確認のまま。調べた資料は次のとおり（いずれもテキストで読めた。画像のみの資料は無い）。
  - [TETR.IO Wiki の Mechanics](https://tetrio.wiki.gg/wiki/Mechanics)（Gravity と Lock Delay の節。Gravity の URL は本ページへ転送される）: 単位 G と 500 ms のロック遅延を記載。既定の G 値とリセット上限の数は記載なし。
  - [TETR.IO Wiki の Custom](https://tetrio.wiki.gg/wiki/Custom): 既定は Marathon 相当とだけ記載。数値なし。
  - TETR.IO Wiki の検索（「lock reset gravity」「reset limit」「infinite lock」「gravity default」「immobile」）: 該当の数値を含むページは見つからず。
  - [Tetris Guideline（tetris.wiki）](https://tetris.wiki/Tetris_Guideline): Guideline の 15 回の上限を再確認。TETR.IO の数値は含まない。
  - 未取得: TETR.IO の公式な仕様文書（開発元の公開資料）は見つからず、取得もできなかった。
- 2026-12-27 の追加調査（2 回目。テキストで読めた資料のみ。画像のみの資料は無い）: 確定できた項目は 0 件で、TETR.IO の 2 件は引き続き未確認である。
  - [TETR.IO 公式サイトの About](https://tetr.io/about/): 開発元の紹介のみで、落下やロックの数値は無し。試した公式の Guideline・FAQ・ヘルプ・パッチノートの URL（tetr.io/about/guideline ほか）は 404 で、取得できなかった。
  - [Hard Drop Wiki の TETR.IO](https://harddrop.com/wiki/TETR.IO): ゲームモードの説明のみで、重力・ロック遅延の数値は無し。
  - [Hard Drop Wiki の Infinity](https://harddrop.com/wiki/Infinity): 「最近の Guideline 系ゲームではロック遅延の再設定が 15 回まで」と書くが、TETR.IO の記述ではない。Guideline の 15 回を補う出典として参考になる（TETR.IO の上限ではない）。
  - [TETR.IO Wiki の Lock Delay](https://tetrio.wiki.gg/wiki/Lock_Delay)（Mechanics へ転送）: 既定 500 ms のみ。上限の記述は無し。
  - [TetrisWiki の Gravity](https://tetris.wiki/Gravity): 曖昧さ回避のページで、数値は無し。
  - 公開リポジトリの [tetrio/faq](https://github.com/tetrio/faq)（README のみ確認。GitHub の本体は取得できず、raw の README は重力の記述なし）、[lemoncove/tetrio-bot-docs](https://github.com/lemoncove/tetrio-bot-docs)（README のみ。重力の記述なし）、[halp1/triangle](https://github.com/halp1/triangle)（README と `src/index.ts` の先頭のみ。重力の記述なし）。ソースの全体は確認できず、互換実装の既定値は未確認である。
- 出典の資料は、TETR.IO の公式サイト（About のみ）を除き、コミュニティの Wiki・解説・公開リポジトリである。公式文書で再確認するまでは「資料で確認した」値として扱う。
- 本節の既定値は変更しない。コードとテストは変えない。

### テストで固定した規則

`tests_cpp/gravity_policy_test.cpp` で次を固定する。いずれも仕様 [重力とロック待ち.md](重力とロック待ち.md) との一致であり、Python 版との一致ではない。

- 既定値の間隔 30 tick で、30 tick 目に1行落下する。
- 既定値のロック遅延 30 tick で、接地後の 30 tick 目にだけロックが返る。
- 既定値のリセット上限 15 回で、15 回目まで許可し、16 回目の移動ではロック待ちが 0 に戻らない。
- 接地中は重力カウンタが進まず、落下もしない。
- 接地していない時の移動では、ロック待ちのリセット回数が増えない。
- 新しいミノが出現すると、リセット回数とロック待ちが 0 に戻り、落下カウンタだけが 1 になる。

### 残る未解決事項

- 既定値の出典は、上の「既定値の出典」節で確かめた。ロック遅延とリセット上限は資料と一致し、落下間隔は Guideline のレベル 1 と一致しない。TETR.IO の落下間隔の数値とリセット上限は未確認である。Python 版に基準が無いことは変わらない。
- Python 版に重力を新設するかは未決定である。新設しない場合は、C++ の仮置きを正とし、本節の判断を確定扱いにする。
- [TETRIO準拠ルール.md](TETRIO準拠ルール.md) は lock reset を TETR.IO 準拠の項目としているが、数値は未検証である。
- R12 の備考「lock reset は未対応」は、`GravityPolicy` にリセット上限の実装があるため食い違う。R12 の行は本作業の編集範囲外のため、別作業で直す。

## 未確認の点

- CI の実行状態（Linux と Windows の C++ build と CTest の成否）は、本書では確認していません。
- 旧 Python テスト（`tests/`）と C++ テスト（`tests_cpp/`、`core/`、`runtime/` のテスト）の対応は、項目ごとには照合していません。
- TETR.IO 準拠の基礎値と項目の出典は [TETRIO準拠ルール.md](TETRIO準拠ルール.md) に従い、未検証です。
- [CPU_Hold判断.md](CPU_Hold判断.md) は「現行の `decide_cpu` は Hold を扱わない」と書いていますが、コードには `decide_cpu_with_hold` があります。設計書の更新が必要かは、この作業では判断していません。
- SDL 版のレベル表示と [配布入口の切替計画.md](配布入口の切替計画.md) の記述が食い違います（R48）。

## R24 対戦の観測の確認

- 確認日: 2026-12-26。対象は未着手の項目のうち、R36、R37、R49 が前提とする R24 である（依存元が最も多い）。
- 追加した範囲: `VersusPlayerObservation`（own、opponent、incoming_garbage、opponent_incoming_garbage）と `observe_versus(session, player)`。Python 版の `VersusPlayerObservation` の 4 項目と同じ形にした。
- 規則: 自分と相手の公開観測は、既存の `observe_player` で別々に作る。ゲージは `VersusSession::result` の `incoming_garbage` を読む。セッションは読むだけで変更しない。
- 確認: `tests_cpp/observation_test.cpp` の `check_versus_observation_is_viewed_from_each_player`。視点 0 と 1 で own と opponent が入れ替わること、ゲージが入れ替わること、相手の操作が自分の観測を変えないこと、範囲外の player が `std::invalid_argument` になることを確かめる。
- 範囲外（未完了のまま）: 対戦の CPU への接続（R36、R37）と、対戦画面（R49）は対象外。ベンチマークの妨害の扱い（R52）は変えていない。

## R20 相殺のキューとタイミングの設計

- 確認日: 2027-01-02。対象は未着手の R20 である。R20 は R18（攻撃量の TETR.IO 準拠）と R22（おじゃまのキュー、遅延、messiness、識別）の前提になる。
- 結論: 保留おじゃまを整数 1 個（`queue_attack` と `PlayerResult::incoming_garbage`）から、攻撃パケットの順序付きキューへ置き換える。数量の相殺（R19 の `cancel_attack`）は残し、パケット単位の相殺から呼ぶ。
- 対応づけた TETR.IO 準拠ルールの項目（[TETRIO準拠ルール.md](TETRIO準拠ルール.md)）:
  - §11 Garbage / Cancel: pending garbage queue、attack packet、travel delay、insertion timing、opening 14 pieces の cancel。本節の中心。
  - §6 基礎attack、§10 Garbage clear bonus: パケットの量の入力元。量の式は R17・R18 の範囲で、本節では扱わない。
  - §4 Gravity / Lock: ロックを時刻の単位として使う。tick 規則（gravity、lock、ARE）は R11 の範囲で、本節では扱わない。
  - 実装優先順位 6（garbage packet queue / cancel）、7（opening 14-piece 特殊 cancel）、9（tick timing）: 本節は 6 と 7 を対象とし、9 は R11 へ送る。
  - §11 の hole column、change-on-attack 系 messiness、識別: R22 へ送る。
- C++ 側の型（提案・未実装）:
  - `AttackPacket`（新規、`core/include/kadoka/tetris/garbage_queue.hpp`）: `amount`（おじゃま行数。1 以上）、`sent_lock_id`（送られたロックの id。遅延の起点）、`delay_locks`（遅延のロック数。既定値 0。実際の値は未検証）。
  - `GarbageQueue`（新規、同じファイル）: 保留パケットを送られた順に持つ。内部は `std::deque<AttackPacket>`。盤面と乱数は持たない。
- 関数（提案）:
  - `void GarbageQueue::push(AttackPacket packet)`: 末尾へ積む。`amount` が 1 未満なら `std::invalid_argument`。
  - `int GarbageQueue::total() const`: 保留量の合計を返す。`PlayerResult::incoming_garbage` の供給元になる。
  - `int GarbageQueue::cancel(int outgoing)`: 先頭のパケットから `cancel_attack` 相当の数量相殺を順に行い、相殺後に残った送る量を返す。途中で割れるパケットは `amount` を減らす。
  - `std::vector<AttackPacket> GarbageQueue::pop_due(std::uint64_t lock_id)`: 先頭から順に、`sent_lock_id + delay_locks <= lock_id` を満たすパケットを取り出す。満たさない先頭で止まる。
  - `VersusSession::queue_attack(int player, int amount)`: 既存の公開挙動（`outgoing_attack` と相手の保留量の更新）を保ったまま、内部でパケットを作って相手の `GarbageQueue` へ push する。
  - `VersusSession::advance()`: 既存の順序（集計、相殺、ロックしたプレイヤーへの適用）を変えない。相殺は `GarbageQueue::cancel` を使い、適用は `pop_due` の結果を 1 個ずつ盤面へ入れる。
- 責務の境界:
  - 攻撃量の式（`attack_rules.hpp` の `attack_for_clear`）: 消去結果から量だけを返す。キュー、時刻、盤面を持たない。
  - `GarbageQueue`: パケットの順序、数量相殺、遅延の判定。盤面、乱数、ロック処理を持たない。
  - `VersusSession`: 両プレイヤーの `GarbageQueue` の所有、ロックの処理順、穴列の乱数（`garbage_state_`）、盤面への適用。
  - `GameState`: `add_garbage` の提供のみ。キューを知らない。
  - 観測（R24）: `incoming_garbage` は `GarbageQueue::total()` と同じ値を返す。R24 の既存テストを変えずに通ることを条件にする。
- タイミング（提案）:
  - 時刻の単位はロック数（`lock_id`）とし、tick は使わない。既存の `advance` と `seen_lock_ids_` がロック単位で動いているため。
  - 1 回の `advance` で、(1) 新しいロックごとに攻撃を作って相手の queue へ push、(2) 両 queue を相殺、(3) ロックしたプレイヤーの due パケットを適用、の順に行う。
  - `delay_locks` の既定値 0 は現行の即時適用と一致する。TETR.IO の travel delay、garbage cap、insertion timing の値は未検証。
  - opening 14 pieces の 2 倍 cancel は §11 の記述どおりとする。数値の出典と「最初の 14 pieces」の数え方（`pieces_locked()` を使う案）は未検証。
- 既存 API との互換:
  - `cancel_attack(incoming, outgoing)` の signature は変えない。`GarbageQueue::cancel` から呼ぶ。
  - パケットが 1 個のとき、全量適用は現行の `apply_pending_garbage` と同じ結果になること。
- テスト（提案、実装時に作成）:
  - `garbage_queue_test.cpp`: push の順序、`amount` 0 以下の拒否、`cancel` が先頭から割れること、`pop_due` の遅延（`delay_locks` 0 は即時、2 なら 2 ロック後）。
  - 既存の `versus_session` 系テスト（R19、R21、R23、R24）が通ること。
  - 同じ `garbage_seed` と同じ操作列で結果が一致すること。
- 未検証・未決:
  - TETR.IO の travel delay、garbage cap、insertion timing の値と、opening 14 pieces の数え方。
  - 同じロックで複数パケットが出た時の順序、Surge による分割。R22 で確定する。
  - 本節の型と関数名は提案で、C++ にはまだ無い。`CMakeLists.txt` への追加は実装時に行う。R20 の状態は「未着手」のまま変えない。

## R55 ランタイム橋のベンチマークの計測項目

- 確認日: 2027-01-02。対象は R55（ランタイム橋のベンチマーク）の計測項目である。
- 読んだ対象: 旧版 `src/tetris/benchmark/runtime_bridge_benchmark.py`、旧版の橋 `src/tetris/learning/native_runtime.py`、C++ 版 `benchmarks_cpp/headless_runtime_benchmark.cpp`（CMake の `kadoka_tetris_runtime_benchmark`）。読解による対応であり、両方を実行して確かめてはいません。
- 差分の定義: 計測の範囲、経路、出力の形式、または検査内容が一致しない項目を「差分あり」とする。
- 件数: 16 項目。差分なし 4 件、差分あり 12 件。

| 計測項目 | 旧版 | C++ | 差分 |
|----------|------|-----|------|
| 設定値（seed、games、ticks_per_game、warmup、repeats） | ○ | ○ | 差分なし（値は同じ。旧版は configuration に入れ子で出す） |
| workers（worker 数） | ○ | × | 差分あり（C++ 版の CLI に `--workers` が無く、単一スレッドだけを計測するため） |
| median_startup_ms | ○ | ○ | 差分あり（旧版は NativeRuntime の生成に共有ライブラリの読み込みを含む。C++ 版は HeadlessRuntime の生成だけを計測するため） |
| median_observations_per_second | ○ | ○ | 差分あり（旧版の batched 経路は observe_many で一括観測し、serial 経路は player ごとに observe を呼ぶ。C++ 版は player ごとに observe を呼ぶ） |
| median_tick_advances_per_second | ○ | ○ | 差分あり（旧版の batched 経路は submit_many で一括提出する。C++ 版は player ごとに submit_proposal を呼ぶ） |
| median_decision_roundtrips_per_second | ○ | ○ | 差分あり（旧版は ctypes の橋を経由する。C++ 版は Runtime を直接呼ぶ。両者の比較そのものが目的のため、測る経路が違う） |
| median_fixed_horizon_episodes_per_second | ○ | ○ | 差分なし（算出式は games を合計時間で割る形で同じ。経路の違いは上の decision の行と同じ） |
| trace_checksum（観測・提案の FNV-1a 合成） | ○ | ○ | 差分なし（同じ FNV の手順と同じ項目順。盤面の占有 cell は (x, y) の順で、旧版は index 順、C++ 版は (y, x) でソートして同じ順になる。旧版は C++ の値と一致しない場合に失敗する） |
| 行動の生成（choose_actions の 0〜6 の対応） | ○ | ○ | 差分なし（move_left、move_right、rotate_cw、rotate_ccw、soft_drop、hard_drop、hold の順で同じ） |
| 実行の整合性検査（repeat 間の一致、native との一致、processed tick の確認） | ○ | ○（repeat 間のみ） | 差分あり（C++ 版は native と Python の一致、worker の一致、advance の戻り値の tick 確認を行わない。advance の戻り値は捨てている） |
| worker_scaling（single/parallel の games per second、speedup、matching_worker_traces） | ○ | × | 差分あり（C++ 版に thread worker が無いため） |
| batch_speedup_vs_serial_bridge | ○ | × | 差分あり（C++ 版に serial と batched の区別が無いため） |
| roundtrip_slowdown_vs_native | ○ | × | 差分あり（旧版の run_comparison が算出する比較値で、C++ 版は native 自身の結果だけを出すため） |
| matching_trace | ○ | × | 差分あり（旧版の run_comparison が出す一致の判定。C++ 版は checksum を出すだけのため） |
| 実行環境（python_version、python_implementation、platform） | ○ | × | 差分あり（旧版だけが Python の実行環境を記録するため） |
| scope（結果の種類名） | ○ | ○ | 差分あり（名称が違う。旧版は python_ctypes_bridge_serial、python_ctypes_bridge_batched、python_ctypes_thread_workers。C++ 版は native_headless_baseline） |

## 変更履歴

- 2026-12-24: 初版。Issue #20 と #36 の残作業を、Python 版と C++ 版の差分から整理した。
- 2026-12-24: R11 の重力の規則を比較した。Python 版に規則が無いことを記録し、C++ の既定値と仕様どおりの規則をテストで固定した。
- 2026-12-26: R24 の対戦の観測を完了した。依存元（R36、R37、R49）が最も多い未着手項目を選んだ。

## 次の一手（未着手・未確認）

未着手 6 件（R20、R22、R28、R53、R56、R57）と未確認 2 件（R29、R41）について、次の一手を示します。順番は「残作業の優先順」の番号に対応します。設計と文書は主担当が行い、ソースの変更は `implementer` 系のサブエージェントに渡します。

| 項目 | 状態 | 次の一手 | 完了条件 | 順番 |
|------|------|----------|----------|------|
| R20 相殺のキューとタイミング | 未着手 | 主担当が [TETRIO準拠ルール.md](TETRIO準拠ルール.md) で queue、packet、タイミングの規則を確定する。確定後、`implementer` が C++ core に相殺キューを追加する。 | 相殺キューと packet のテストが通る。R18 の攻撃量と接続される。 | 5 |
| R22 おじゃまのキュー、遅延、messiness、識別 | 未着手 | R20 と同じ規則文書で、遅延、messiness、識別の範囲を確定する。確定後、`implementer` が実装する。 | おじゃまのキュー、遅延、messiness、識別のテストが通る。R20 のキューと共通の経路で動く。 | 5 |
| R53 CPU の強さ比較と重みの sweep | 未着手 | R18 と R37 の完了後、`implementer` が比較と sweep の CLI を追加する。旧 Python 版の `standard_cpu_comparison.py` と `standard_cpu_weight_sweep.py` の出力形式を主担当が確認する。 | 全強さの比較と sweep が CLI で実行でき、テストが通る。出力形式が旧版と一致する。 | 12 |
| R28 JSONL の TCP 待ち受け | 完了 | [JSONL_TCP待ち受け.md](JSONL_TCP待ち受け.md) の設計（127.0.0.1、受信キュー、エラー応答）を主担当が確定する。その後 `implementer-sonnet` が実装する。R25 の応答形式の確認が前提。 | 127.0.0.1 だけで listen し、エラー応答のテストが通る。設計書の状態を更新する。配布切替計画の段階 2 を満たす。 | 13 |
| R29 外部 AI プロセスの接続 | 未確認 | 主担当が [配布入口の切替計画.md](配布入口の切替計画.md) の段階 2 の注記から、外部 AI を使う利用者の有無を確認する。必要なら R28 の後に backend 境界を設計し、実装する。不要なら設計書に不要と記録する。 | 必要か不要かが設計書に記録されている。必要な場合は接続のテストが通る。 | 14 |
| R41 AI 実験の評価と計画の移植要否 | 未確認 | 主担当が研究用の優先度を確認し、移植するかを決める。移植する場合は、R17 や R18 の完了後に `implementer` へ分割して渡す。 | 移植の要否が本書に記録されている。移植する場合は対象ごとにテストが通る。 | 17 |
| R56 配布の入口（C++ ビルドへの切替） | 未着手 | [配布入口の切替計画.md](配布入口の切替計画.md) の段階 0 の決定を主担当が確認する。段階 1（並行の入口）を `implementer` が進め、段階 3 の条件（R28 を含む）を満たした後に `build.bat` を切り替える。 | 段階 3 の完了条件を満たし、`build.bat` の切替が 1 コミットで戻せる。 | 18 |
| R57 旧 Python core の撤去 | 未着手 | 配布の切替（R56）が終わった後に行う。`src/tetris/core/` と `src/tetris/application/` の依存を確認してから、`implementer` が撤去する。学習とツールの用途は残す。 | `src/tetris/core/` が削除され、テストと CI が通る。学習とツールから旧 core への参照が無い。 | 19 |

根拠（完了の印を付けた項目）:

- R28: S53（127.0.0.1 の受理サーバ）、S55（成功・不正 JSON・KT_OUT_OF_RANGE の実ソケット統合テスト）、S60（1 接続で複数行の応答を確かめる統合テスト）。
