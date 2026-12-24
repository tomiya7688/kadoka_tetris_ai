# CPU Hold判断

## 要約

- 目的: CPUが現在のミノと保有中のミノ（Hold）を比べ、Holdを選ぶかを判断するための設計案を定める。
- 状態: 提案
- 最終確認日: 2026-12-24
- 親ページ: [設計書の目次](../README.md)
- 関連: [CPU移植範囲](CPU移植範囲.md)、[モンテカルロ探索](モンテカルロ探索.md)

現行の `decide_cpu` は操作中のミノだけを受け取り、Holdを扱わない。`cpu_decision_to_commands` も移動・回転・HardDropしか出さない。この文書は、`decide_cpu` に保有中のミノとHold可否を渡し、Holdの評価が現在のミノより高い時だけHold指令を先頭に出す設計を提案する。実装はまだ行わない。

## 目的

- CPUがHoldを使い、現在のミノを置きにくい時に保有ミノへ切り替えられるようにする。
- 判断は既存の盤面評価（`BoardWeights` と攻守モードの倍率）を使い、評価の基準を増やさない。
- 既存の呼び出し（Hold無しの判断）と既存テストの期待値を変えずに導入する。

## 現状

| 対象 | 現状 |
| --- | --- |
| `decide_cpu`（`core/include/kadoka/tetris/cpu_controller.hpp`） | 引数は `board`・`current`・`next`・`base_weights`・`strength`・`situation`。Holdの情報は受け取らず、「ホールドは扱わない」と定義している。 |
| `CpuDecision` | `placement`・`mode`・`mode_weights`・`action_interval_ticks` のみ。Holdの指示は持たない。 |
| `cpu_decision_to_commands`（`runtime/src/cpu_action_runner.cpp`） | `placement_to_actions` で得た移動・回転・HardDropを、行動間隔つきの `SemanticCommand` 列へ変換する。`SemanticAction::Hold` は列挙値として存在するが、CPUは出さない。 |
| `GameState::hold_piece()`（`core/src/game_state.cpp`） | 保有ミノを入れ替える。`hold_used_` が真なら失敗する（1ミノにつき1回）。保有が空なら次のミノを出す。 |
| 保有状態の参照 | `GameState::hold()` と `GameState::hold_used()` で、保有ミノとHold可否を読める。 |
| `runtime/src/headless_runtime.cpp` | `SemanticAction::Hold` を受けると `game.hold_piece()` を呼ぶ。Hold指令の実行経路はある。 |

Python側の `src/tetris/cpu/visible_placement_planner.py` は保有ミノを候補に含めている（148行付近）。これはC++の `decide_cpu` とは別の実装であり、この文書の対象外とする。

## 設計案

### 1. `decide_cpu` に保有ミノとHold可否を渡す

- 保有状態を表す値として `HoldContext` を新設する案を採る。
  - `held`: 保有中のミノ（空なら保有なし）。
  - `can_hold`: 今のミノでHoldできるか（`GameState::hold_used()` の否定）。
- `decide_cpu` に `HoldContext` を引数として追加する。既存の5引数の呼び出しは、`HoldContext{}`（保有なし・Hold不可）を既定値にする重載で残す。
- `HoldContext` の既定値は「Hold不可」とし、既存の呼び出しでHoldが選ばれないようにする。

### 2. Holdの評価を比べる条件

Holdを選ぶ候補は次の2つの評価を比べて決める。

- 現在のミノを置く場合: 現行どおり `current` の配置候補から最良の評価（`ScoredPlacement::score`）を得る。
- Holdする場合: 入れ替え後に操作するミノ（保有があれば `held`、保有が空なら `next[0]`）の配置候補から最良の評価を得る。保有が空の時は現在のミノが保有に入り、`next` は1つ前へずれる。

Holdを選ぶ条件は次のとおり。

- `can_hold` が真であること。偽なら評価せず、Holdを選ばない。
- Hold後の評価が現在のミノの評価より大きいこと。同点は現在のミノを置く。
- 切替の揺れを防ぐため、差が閾値を超えた時だけHoldする案を検討する（閾値は未決の点を参照）。

評価の比較には、同じ攻守モードの重みを使う。モードの倍率は現行どおり `base_weights` に掛けてから両方に同じ値で適用する。

探索の深さが2以上の時は、Hold後の先読みの `next` を1つずらして使う（保有が空なら `next[1..]`、保有ありなら `next` をそのまま使う）。

### 3. Hold時の指令の追加

- `CpuDecision` にHoldの有無を表すフィールド `hold`（真偽値、既定値は偽）を追加する。
- `cpu_decision_to_commands` は `hold` が真なら、先頭に `SemanticAction::Hold` を1つ出す。続く配置の指令は、Hold後に出現するミノの初期位置（`GameState::spawn` と同じ `((盤面の幅 - 4) / 2, 0)`）から組み立てる。
- Hold指令も行動間隔の対象とし、`start_tick` から `action_interval_ticks` ずつ後ろへ割り当てる。
- Hold後のミノ種別を `cpu_decision_to_commands` が知る方法は未決（下記）。

## 影響範囲

| 対象 | 影響 |
| --- | --- |
| `tests_cpp/cpu_controller_test.cpp` | `decide_cpu` を5引数で呼ぶ既存テスト（111・142・161・189・215・218・238行付近）は、既定値の重載で同じ期待値を保つ。Hold判断の新しいテストを追加する。 |
| `tests_cpp/cpu_action_runner_test.cpp` | `CpuDecision` の既定値が `hold = false` なら、既存の期待値（指令数・tick・sequence）は変わらない。Hold付きの決定で先頭がHoldになることを追加で確認する。 |
| `runtime/src/benchmark_runner.cpp` と `benchmarks_cpp/headless_runtime_benchmark.cpp` | ベンチマークで `HoldContext` を渡すと、CPUの選択と盤面のハッシュが変わる。既存の期待値（`docs/CPUベンチマーク.md` の結果）は、Hold無効のままなら変わらない。Hold有効版の数値は別に記録する。 |
| `tests_cpp/game_state_test.cpp`・`tests_cpp/versus_attack_pipeline_test.cpp` | `GameState::hold_piece` の仕様は変えない。期待値は変わらない。 |
| Python側（`src/tetris/cpu/visible_placement_planner.py`） | 変更しない。C++との判断の違いは別途扱う。 |

既存の期待値を変えるのは、ベンチマークの「Hold有効」版だけである。それ以外は既定値により変わらない。

## 未決の点

1. `HoldContext` を新設するか、`held` と `can_hold` を引数で直接渡すか。
2. Hold後のミノ種別を `cpu_decision_to_commands` へどう渡すか。候補は、`CpuDecision` に Hold後のミノを持たせる案、または `from` と `next` を引数に追加する案である。
3. Holdを選ぶための閾値（差が何点以上なら切り替えるか）。0を既定とするか、一定の差を必要とするか。
4. 保有が空の時の評価で、`next[0]` の後の先読みをどこまで使うか。
5. 強さの段階（`CpuStrength`）ごとにHoldを有効にするか。Easyでは無効とするか。
6. Hold判断を `situation`（攻守モード）と組み合わせるか。
7. 既存の5引数の `decide_cpu` を残すか、呼び出し側を一括で移行するか。

## 検証

- 正常系: 保有が空で `can_hold` が真、Hold後の評価が高い時、`hold` が真の決定と先頭がHoldの指令列になることを確認する。
- 正常系: `can_hold` が偽の時は `hold` が偽のままになることを確認する。
- 異常系: 保有ミノの配置候補が無い時は、Holdを選ばないことを確認する。
- 互換性: 既存の5引数呼び出しと既存テストの期待値が変わらないことを確認する。
- 完了条件: 未決の点が決まり、`python3 tools/check_docs.py docs` が通ること。実装時は `tests_cpp` の該当テストを追加して通すこと。

## 関連資料

- 実装: `core/include/kadoka/tetris/cpu_controller.hpp`、`core/src/cpu_controller.cpp`、`runtime/src/cpu_action_runner.cpp`、`core/src/game_state.cpp`
- テスト: `tests_cpp/cpu_controller_test.cpp`、`tests_cpp/cpu_action_runner_test.cpp`、`tests_cpp/game_state_test.cpp`
- 関連設計: [CPU移植範囲](CPU移植範囲.md)、[モンテカルロ探索](モンテカルロ探索.md)
