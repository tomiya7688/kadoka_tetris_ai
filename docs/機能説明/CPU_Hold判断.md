# CPU Hold判断

## 要約

- 目的: CPUが現在のミノと保有中のミノ（Hold）を比べ、Holdを選ぶかを判断する。
- 状態: 判断と、Hold後の操作列の組み立て（入れ替え後のミノの種別と出現位置から組む7引数版）は実装済み。
- 最終確認日: 2026-12-24
- 親ページ: [設計書の目次](../README.md)
- 関連: [CPU移植範囲](CPU移植範囲.md)、[モンテカルロ探索](モンテカルロ探索.md)

CPUは、現在のミノの最良評価と、入れ替え後のミノの最良評価を、同じ攻守モードの重みで比べる。入れ替え後の評価が大きい時だけHoldを選ぶ。判断は `decide_cpu_with_hold`（`HoldContext` を受ける）で行い、7引数の `decide_cpu` はこれへ委譲する。既存の6引数の `decide_cpu` は `HoldContext{}`（保有なし・Hold不可）として扱うため、従来どおりHoldを選ばない。

## 目的

- CPUがHoldを使い、現在のミノを置きにくい時に保有ミノへ切り替えられるようにする。
- 判断は既存の盤面評価（`BoardWeights` と攻守モードの倍率）を使い、評価の基準を増やさない。
- 既存の呼び出し（Hold無しの判断）と既存テストの期待値を変えずに導入する。

## 現状（実装後）

| 対象 | 状態 |
| --- | --- |
| `decide_cpu`（6引数） | 既存の呼び出し向け。`HoldContext{}` へ委譲するため、Hold は選ばない（`hold` は常に偽）。 |
| `decide_cpu`（7引数、`HoldContext`） | `decide_cpu_with_hold` へ委譲する。Hold を選べる経路。 |
| `decide_cpu_with_hold` | Hold の判断本体（`core/src/cpu_controller.cpp`）。 |
| `CpuDecision::hold` | 実装済み。既定は偽。 |
| `cpu_decision_to_commands`（`runtime/src/cpu_action_runner.cpp`） | 7引数版は `hold` が真なら操作列の先頭へ `SemanticAction::Hold` を追加し、配置の操作列を `after_hold`（Hold後のミノの種別と出現位置）から組む。6引数版は `hold` が偽の時だけ使い、`hold` が真で配置がある時は `std::invalid_argument` を送出する。 |
| `GameState::hold_piece()`（`core/src/game_state.cpp`） | 変更なし。`hold_used_` が真なら失敗する（1ミノにつき1回）。 |
| `runtime/src/headless_runtime.cpp` | 変更なし。`SemanticAction::Hold` を受けると `game.hold_piece()` を呼ぶ。 |

Python側の `src/tetris/cpu/visible_placement_planner.py` は保有ミノを候補に含めている。これはC++の判断とは別の実装であり、この文書の対象外とする。

## 設計

### 1. 保有状態の入力（`HoldContext`）

- `HoldContext` を新設し、`held`（保有ミノ、空なら保有なし）と `can_hold`（今のミノでHoldできるか）を持つ。
- `decide_cpu_with_hold` と7引数の `decide_cpu` が `HoldContext` を受ける。
- 6引数の `decide_cpu` は `HoldContext{}` を使い、Hold不可として従来どおりの決定を返す。

### 2. Hold を選ぶ条件

- 現在のミノの最良配置を、攻守倍率を掛けた重みで選ぶ（従来どおり）。
- `can_hold` が偽、強さが Easy、現在のミノに配置候補が無い、のいずれかなら Hold しない。
- 入れ替え後のミノは、保有があれば `held`、保有が空なら `next[0]` とする。先読みは保有ありなら `next`、保有が空なら `next[1..]` を使う。
- 入れ替え後のミノの最良配置を、同じ攻守倍率の重みで選ぶ。候補が無ければ Hold しない。
- 入れ替え後の評価が現在のミノの評価より大きい時だけ Hold し、配置を入れ替え後のものにする。同点は現在のミノを置く。

### 3. Hold指令

- `CpuDecision` に `hold`（既定は偽）を持たせる。
- `cpu_decision_to_commands` は `hold` が真なら、先頭に `SemanticAction::Hold` を1つ出す。Hold指令も行動間隔の対象とし、`start_tick` から `action_interval_ticks` ずつ後ろへ割り当てる。
- Hold後の操作列: 呼び出し側（`after_hold` を作る側）が、入れ替え後のミノ種別（保有ミノ、保有が空なら次のミノ）と、`GameState::spawn` と同じ出現位置 `((盤面の幅 - 4) / 2, 0)`・回転0 の `ActivePiece` を渡す。`cpu_decision_to_commands` は `hold` が真の時にその位置を出発点にする。`after_hold` の種別が配置を作ったミノと一致するかは検査しない（呼び出し側の責任）。

## 影響範囲

| 対象 | 影響 |
| --- | --- |
| `tests_cpp/cpu_controller_test.cpp` | 6引数の `decide_cpu` の既存テストは期待値を変えない。Hold の正常系・異常系のテストを追加済み。 |
| `tests_cpp/cpu_action_runner_test.cpp` | `hold` 既定値が偽なら既存の期待値は変わらない。Hold 付きの先頭指令（先頭が Hold、続きが保持ミノの出現位置からの操作列）と、6引数版の拒否を検査する。 |
| `runtime/src/benchmark_runner.cpp` と `benchmarks_cpp/headless_runtime_benchmark.cpp` | 6引数の経路を使うため、既存のベンチマーク結果は変わらない。Hold 有効版の数値は未計測。 |
| `tests_cpp/game_state_test.cpp`・`tests_cpp/versus_attack_pipeline_test.cpp` | `GameState::hold_piece` の仕様は変えないため、期待値は変わらない。 |
| Python側（`src/tetris/cpu/visible_placement_planner.py`） | 変更しない。C++との判断の違いは別途扱う。 |

## 決めた事項

設計の未決の点は次のとおり決めた。基準が無い点は、既存テストが通る最小の変更とした。

1. `HoldContext` を新設する。引数の意味を一箇所にまとめるため。
2. Hold後のミノ種別の受け渡しは、`cpu_decision_to_commands` の7引数版に `after_hold` を渡す形で決める。`CpuDecision` にミノ種別を持たせる案は、`core/` の変更を伴うため採らない。
3. 閾値は0（差が正なら切替）。基準が無く、同点は現在のミノを置く既存の規則で足りるため。
4. 保有が空なら `next[0]` を入れ替え後、先読みは `next[1..]`。設計の記述どおりで、先読みを1つずらすため。
5. Easy では Hold しない。基準が無く、弱い段階では判断を増やさない既定が安全なため。
6. 両評価に同じ攻守倍率を掛ける。比較の公平性を保つため。
7. 6引数の `decide_cpu` は残し、`HoldContext{}` を使う。既存の呼び出しと期待値を変えないため。

## 検証

- 正常系: 保有が空・`can_hold` が真で、入れ替え後の評価が高い時は `hold` が真で、配置は入れ替え後のミノのものになる（`test_hold_chosen_when_held_is_better`、`test_hold_empty_uses_next_front`）。
- 使わない場合: 同点（`test_hold_tie_keeps_current`）、Easy（`test_hold_disabled_for_easy`）、入れ替え後の配置が無い（`test_hold_without_swapped_placement`）では `hold` が偽のまま。
- `can_hold` が偽の場合: 保有があっても `hold` は偽のまま、従来の決定と一致する（`test_hold_chosen_when_held_is_better`、`test_decide_cpu_hold_overload`）。
- 互換性: 6引数の `decide_cpu` は `hold` が常に偽で、既存テストの期待値を保つ（`test_decide_cpu_hold_overload`、既存の各テスト）。
- 完了条件: `ctest --test-dir build-cpp -R cpu_controller` が通ること。`python3 tools/check_docs.py docs` が通ること。

## 関連資料

- 実装: `core/include/kadoka/tetris/cpu_controller.hpp`、`core/src/cpu_controller.cpp`、`runtime/src/cpu_action_runner.cpp`、`core/src/game_state.cpp`
- テスト: `tests_cpp/cpu_controller_test.cpp`、`tests_cpp/cpu_action_runner_test.cpp`、`tests_cpp/game_state_test.cpp`
- 関連設計: [CPU移植範囲](CPU移植範囲.md)、[モンテカルロ探索](モンテカルロ探索.md)
