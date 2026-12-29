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

## 対戦での Hold 利用

### 要約

- 目的: 対戦（`runtime/src/versus_autoplay.cpp` の `step_cpu_player`）で Hold を使うかを決める。
- 結論: 案 A（6 引数の `decide_cpu` のまま Hold を使わない）を採用する。案 B（7 引数へ移し、`apply_action` と `after_hold` を対戦に通す）は別の単位とし、移す条件を満たした時に着手する。
- 理由: 現在の対戦は 6 引数版を使い、Hold は常に偽である。Hold 有効版の対戦の数値は未計測で、B は結果とテストの期待値を変えるため、計測なしに採る根拠が無い。
- 最終確認日: 2026-12-25

### 現状（コードの確認）

- `step_cpu_player` は `decide_cpu`（6 引数、`HoldContext{}` へ委譲）を呼ぶ。そのため `decision.hold` は常に偽で、Hold 指令は出ない。
- `apply_action` は `SemanticAction::Hold` を受けると `std::invalid_argument`（「versus autoplay does not use hold」）を送出する。7 引数版へ移して hold が真になると、この例外が出る。
- 対戦の盤面操作は `GameState` の `move`・`rotate`・`hard_drop` だけを使う。`GameState::hold_piece()` は呼ばれていない。

### 案の比較

| 観点 | A: 6 引数のまま（Hold 無し） | B: 7 引数へ移し、`apply_action` と `after_hold` を対戦に通す |
|------|------------------------------|----------------------------------------------------------------|
| 現状からの変更 | 無し | `step_cpu_player` を 7 引数版へ変え、保有ミノと `can_hold` を `GameState` から渡す |
| 実装量 | 0 行（本節のみ） | 中。`step_cpu_player`（`after_hold` の作成を含む）、`apply_action` の Hold 分岐（例外から `GameState::hold_piece()` の呼び出しへ変更）の 2 箇所 |
| テスト | 既存の `versus_autoplay_test.cpp` と `versus_autoplay_cli_test.cpp` の期待値はそのまま。追加は不要 | 既存の対戦テストは結果が変わるため期待値を見直す。Hold の正常系（保有あり・保有空）と異常系（`can_hold` 偽）を追加する。未実施 |
| 旧版との一致 | 対戦で Hold を使わない点は旧版と異なる可能性がある。旧版の対戦 CPU が Hold を使うかは未確認（`src/tetris/cpu/` は未読） | 単独 CPU の Hold 選択は旧版のテストと同じ規則（[CPUベンチマーク移植](CPUベンチマーク移植.md) の `test_standard_cpu` の行）。対戦での一致は未確認 |
| 数値 | 同じ seed の対戦 CLI の出力を保つ | 同じ seed でも出力が変わる。Hold 有効版の数値は未計測（「影響範囲」の表を参照） |
| 設計書との整合 | 整合する。[配布入口の切替計画](配布入口の切替計画.md) の「CPU 対戦（Hold、妨害と相手の状況）は段階 3 の配布に含めない」と一致し、本書の「既存の呼び出しと期待値を変えない」にも合う | 配布の段階 3 の決定とは矛盾しないが、対戦の Hold は配布の範囲外と決定済みのため、決定の見直しが要る |
| 危険 | 低 | 中。`apply_action` の例外が残ったまま hold を通すと、対戦が例外で止まる |

### 採用の理由

- 対戦の Hold 有効版は未計測で、B は対戦の結果を変える。計測なしに変えると、効果も悪化も確かめられない。
- A は既存の対戦 CLI の出力とテストを変えず、配布の決定とも一致する。B は別の単位（Hold 有効版の計測と、`apply_action` の対応をまとめた実装）で扱う。

### B へ移す条件

次の 3 つが揃った時に、B を別の単位として着手する。

1. Hold 有効版の対戦を同じ seed の範囲で計測し、6 引数版と比べて悪化しないことを確かめる。
2. `apply_action` の Hold 対応と、`step_cpu_player` の 7 引数化を、Hold の正常系・異常系のテストと同じ単位で用意できる。
3. 配布入口の切替計画で、対戦の Hold を配布の範囲へ入れると決める。現在は範囲外と決定済みのため、この決定を変える時に限る。

### 判定（2026-12-27）

- 結論: 3 つとも満たさないため、B は着手せず、案 A のまま `runtime/src/versus_autoplay.cpp` を変更しない。
- 条件 1（未達）: Hold 有効版の対戦の同 seed 計測は無い。`benchmarks_cpp` にも対戦の Hold 有効版の数値は無く、「影響範囲」の表と同じく未計測のまま。計測の対象は B の実装後の経路のため、B を前に計測して満たすこともできない。
- 条件 2（未達）: `apply_action` は `SemanticAction::Hold` で `std::invalid_argument` を送出する（`runtime/src/versus_autoplay.cpp` の Hold 分岐）。`step_cpu_player` は 6 引数の `decide_cpu` を使う。`tests_cpp/versus_autoplay_test.cpp` に Hold の正常系・異常系のテストは無い。
- 条件 3（未達）: `配布入口の切替計画.md` の「CPU 対戦（Hold、妨害と相手の状況）は、段階 3 の配布に含めません。決定済みです。」が残っている。この決定の変更は行っていない。
- 次に見直す時期: 条件 3 の決定が変わった時。その時点で条件 2 の実装とテストを同じ単位で行い、条件 1 の計測をその単位の中で取る。

### 影響範囲

| 対象 | 影響 |
|------|------|
| `runtime/src/versus_autoplay.cpp` | 本節の時点では変更しない。案 A のため、6 引数版の呼び出しと `apply_action` は現状のまま |
| `tests_cpp/versus_autoplay_test.cpp`・`tests_cpp/versus_autoplay_cli_test.cpp` | 変更しない |
| 本書の「影響範囲」（`runtime/src/benchmark_runner.cpp` など） | 変更しない。対戦の Hold を使わないため、既存の記述と一致する |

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
