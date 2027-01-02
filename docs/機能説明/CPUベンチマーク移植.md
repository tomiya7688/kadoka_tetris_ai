# CPUベンチマーク移植

## 要約

- 目的: 旧 Python の CPU ベンチマーク（`src/tetris/benchmark/`）が何を測り、どの形式で出力するかを整理し、C++ 版で同じ項目を測るための範囲と順序を定める。
- 状態: 提案
- 最終確認日: 2026-12-24
- 親ページ: [../README.md](../README.md)
- 関連: [CPU移植範囲.md](CPU移植範囲.md)、[../cpp-core-migration.md](../cpp-core-migration.md)

旧版は、画面を開かずに標準 CPU を単独・比較・重み掃引・対戦で動かし、火力、盤面品質、判断時間を JSON に書き出す。
出力は `benchmark_schema_version`（C++ 版の単独形式は値 4）と `versus_benchmark_schema_version`（値 1）で版を示す。
CPU の部品は [CPU移植範囲.md](CPU移植範囲.md) の段階1から4まで一部が C++ にあるが、戦略（段階5）と準備度は未実装である。
そのため、ベンチマークの実行部分は戦略の移植後に行う。盤面指標と出力形式は先に移せる。
旧版のテストの期待値は、本書の「旧版のテストの期待値」の表を移植後の確認条件として使う。

## 目的と対象

- 旧版が測るもの: 1ゲームまたは対戦の配置数、消去行数、攻撃量、T-Spin・パーフェクトクリア・B2B・最大コンボ、盤面の高さ・穴・凹凸、CPU の判断回数と判断時間（[standard_cpu_benchmark.py](../../src/tetris/benchmark/standard_cpu_benchmark.py) L131〜164、[versus_result.py](../../src/tetris/benchmark/versus_result.py) L15〜32）。
- 対象外: 旧版の CPU の思考内容そのもの（`src/tetris/cpu/` の中身は本書では読んでいない。[未確認の点](#未確認の点)を参照）。
- 旧版の盤面は可視情報だけを使う。ベンチマークは `VisiblePlayerObserver` で観測し、隠し情報を見ない（[standard_cpu_benchmark.py](../../src/tetris/benchmark/standard_cpu_benchmark.py) L15、L62）。
- 旧版は乱数を使わない。ゲームの乱数は `seed` で再現し、対戦の garbage も同じ `seed` を使う（[standard_cpu_versus_benchmark.py](../../src/tetris/benchmark/standard_cpu_versus_benchmark.py) L106〜107）。

## ファイル一覧と役割

| ファイル | 役割 | 出典 |
|----------|------|------|
| `__init__.py` | 公開名（`BENCHMARK_SCHEMA_VERSION`、`VERSUS_BENCHMARK_SCHEMA_VERSION` など）の再エクスポート | [__init__.py](../../src/tetris/benchmark/__init__.py) L1〜24 |
| `board_metrics.py` | 可視盤面から最大列高（`stack_height`）、穴（`holes`）、凹凸（`bumpiness`）を計算する | [board_metrics.py](../../src/tetris/benchmark/board_metrics.py) L8〜55 |
| `result.py` | 単独・比較・重み掃引の結果型と `to_dict`（schema 3） | [result.py](../../src/tetris/benchmark/result.py) L6、L164〜358 |
| `versus_result.py` | 対戦の結果型と `to_dict`（schema 1） | [versus_result.py](../../src/tetris/benchmark/versus_result.py) L6、L15〜187 |
| `standard_cpu_benchmark.py` | 単独ゲームの実行器 `StandardCpuBenchmark` | [standard_cpu_benchmark.py](../../src/tetris/benchmark/standard_cpu_benchmark.py) L31〜191 |
| `standard_cpu_comparison.py` | easy・normal・hard を同じ seed 範囲で順に実行する `StandardCpuComparison` | [standard_cpu_comparison.py](../../src/tetris/benchmark/standard_cpu_comparison.py) L9、L17〜57 |
| `standard_cpu_weight_sweep.py` | 基準重みと、1項目ずつ増減した候補を同条件で実行する `StandardCpuWeightSweep` | [standard_cpu_weight_sweep.py](../../src/tetris/benchmark/standard_cpu_weight_sweep.py) L16〜139 |
| `standard_cpu_versus_benchmark.py` | CPU 同士の対戦を、座席を入れ替えた 2 leg で実行する `StandardCpuVersusBenchmark` | [standard_cpu_versus_benchmark.py](../../src/tetris/benchmark/standard_cpu_versus_benchmark.py) L28〜234 |
| `runtime_bridge_benchmark.py` | C++ ネイティブと Python の ctypes ブリッジの処理量を比べる別系統の計測。CPU ベンチマークではない | 冒頭の説明（L1）と関数の一覧のみ読んだ。本書の対象外 |

## 旧版の機能

### 単独ベンチマーク（`StandardCpuBenchmark`）

- 入力: `level`（easy・normal・hard）、`max_pieces`（既定 100）、`max_ticks_per_piece`（既定 120。CLI からは指定できない）、`weights`（評価重み）、`game_count`、`seed`。
- 処理: `seed + index` の各ゲームで、CPU が行動を選び、入力を流し、tick を進める。`hard_drop` の配置ごとに、消去・攻撃・盤面指標を集計する（[standard_cpu_benchmark.py](../../src/tetris/benchmark/standard_cpu_benchmark.py) L106〜164）。
- 停止条件: 配置数が `max_pieces` に達する、ゲームオーバー、または tick 数が `max_pieces × max_ticks_per_piece` に達する（同 L132）。
- 出力: `CpuBenchmarkReport`。`mode` は `single-level`。
- 検証: `game_count` と `seed` は整数で、`game_count` は 1 以上。違反時は `ValueError`（同 L72〜75）。

### 比較（`StandardCpuComparison`）

- 入力: `max_pieces`、`max_ticks_per_piece`、`weights`、`game_count`、`seed`。
- 処理: `("easy", "normal", "hard")` の順に、同じ `game_count` と `seed` で単独ベンチマークを実行する（[standard_cpu_comparison.py](../../src/tetris/benchmark/standard_cpu_comparison.py) L9、L42〜51）。
- 出力: `mode` は `comparison`。`levels` と `summary_by_level` を持つ。

### 重み掃引（`StandardCpuWeightSweep`）

- 入力: `level`、`max_pieces`、`max_ticks_per_piece`、`base_weights`、`step_fraction`（既定 0.25）、`game_count`、`seed`。
- 検証: `step_fraction` は数値で、有限かつ 0 より大きく 1 以下。違反時は `ValueError`（[standard_cpu_weight_sweep.py](../../src/tetris/benchmark/standard_cpu_weight_sweep.py) L49〜53）。
- 候補: `baseline` を含めて 13 件（評価重み 6 項目 × 2 + 1）。候補は全て同じ `seed` で実行する（同 L99〜139）。
- 候補の作り方: 基準値が 0 でないときは倍率 `1 - step_fraction` と `1 + step_fraction` を掛ける。ラベルは `項目名:倍率x` 形式（例: `holes:0.75x`）。基準値が 0 のときは `±step_fraction` の絶対値を加え、ラベルは `項目名:-step` と `項目名:+step`、`multiplier` は `null`（同 L117〜125）。
- 出力: `mode` は `weight-sweep`。`candidates` は候補ごとの `label`、`changed_weight`、`baseline_value`、`candidate_value`、`multiplier`、`report` を持つ。

### 対戦（`StandardCpuVersusBenchmark`）

- 入力: `level_a`、`level_b`（easy・normal・hard）、`max_pieces_per_player`（既定 100）、`max_ticks_per_piece`（既定 120）、`weights`、`game_count`（seed 数）、`seed`。
- 処理: seed ごとに 2 leg を実行する。1 つ目は A を player 0、2 つ目は A を player 1 に置く（[standard_cpu_versus_benchmark.py](../../src/tetris/benchmark/standard_cpu_versus_benchmark.py) L82〜87、L199〜202）。両 leg とも `VersusSession` を使い、`garbage_seed` は `seed` と同じ値にする（同 L106〜107）。
- 1 tick: 両 player の行動を選び、`session.advance()` で進める。判断時間は行動の選択だけを計る（同 L125〜147）。
- 停止理由: `ko`、`piece-limit`、`tick-limit`、`stopped` のいずれか（同 L210〜220）。
- 勝者: 片方だけがゲームオーバーなら、生存側が勝者。それ以外は `draw`（同 L228〜234）。
- 出力: `mode` は `cpu-versus`。schema は `versus_benchmark_schema_version`（値 1）。

### CLI の既定値（`tetris.main`）

| 引数 | 既定値・選択肢 | 出典 |
|------|----------------|------|
| `--benchmark-cpu` | 既定なし。`easy`・`normal`・`hard`・`all` | [main.py](../../src/tetris/main.py) L80〜85 |
| `--benchmark-weight-sweep` | 既定なし。`easy`・`normal`・`hard` | 同 L86〜91 |
| `--benchmark-versus` | 2 個の値。`easy`・`normal`・`hard` | 同 L92〜99 |
| `--benchmark-weight-step` | 0.25 | 同 L101〜105 |
| `--benchmark-games` | 1 | 同 L107〜111 |
| `--benchmark-max-pieces` | 100 | 同 L113〜117 |
| `--benchmark-seed` | 0 | 同 L119〜123 |
| `--benchmark-output` | 既定なし（下記の既定ファイル名を使う） | 同 L125〜129 |
| `--data-root` | 隠し引数 | 同 L130〜133 |

- 3 つのモードは排他（`--benchmark-cpu`、`--benchmark-weight-sweep`、`--benchmark-versus`）。
- 既定の出力先は `UserData/Logs/` 配下で、`cpu-benchmark.json`、`cpu-versus-benchmark.json`、`cpu-weight-sweep.json` の 3 つ（[main.py](../../src/tetris/main.py) L225、L233、L241）。
- 評価重みは `UserData/Config/standard_cpu.json` から読む（同 L224。ファイルがなければ作られる）。
- `max_ticks_per_piece` は CLI から指定できず、既定の 120 を使う。
- 既定の評価重み（[visible_board_evaluator.py](../../src/tetris/cpu/visible_board_evaluator.py) L13〜18）: `cleared_lines` 3.0、`aggregate_height` -0.35、`max_height` -0.45、`holes` -7.0、`covered_hole_cells` -1.25、`bumpiness` -0.25。
- 難易度（[standard_cpu_profile.py](../../src/tetris/cpu/standard_cpu_profile.py) L14、L26〜40）:

| level | 探索深さ `search_depth` | 行動間隔 `action_interval_ticks` |
|-------|--------------------------|-----------------------------------|
| easy | 1 | 6 |
| normal | 2 | 3 |
| hard | 3 | 1 |

- 先読み割引 `lookahead_discount` の既定値は 0.35。

## 出力形式

### 単独・比較・重み掃引（`benchmark_schema_version` = 4）

- C++ 版の値は 4 である（`BenchmarkSingleReport::benchmark_schema_version` の既定値）。schema 4 では、未計測の項目（攻撃量、T-Spin、パーフェクトクリア、B2B、最大コンボ、tick、判断時間、ピーク時と平均の盤面指標）を出力から省く。旧版の [result.py](../../src/tetris/benchmark/result.py) L6 の `BENCHMARK_SCHEMA_VERSION = 3` は旧版のままであり、旧版テストの期待値（下の表）は原文の 3 を残す。
- 単独（`mode` は `single-level`）の最上位キー: `benchmark_schema_version`、`mode`、`level`、`game_count`、`max_pieces`、`profile`、`evaluator`、`summary`、`games`（[result.py](../../src/tetris/benchmark/result.py) L78〜89。schema 4 でも同じ）。
- `profile` のキー: `implementation_id`、`name`、`search_depth`、`action_interval_ticks`、`lookahead_discount`（同 L28〜37）。実装 ID は `standard-visible-v5`。
- `evaluator` のキー: `evaluator_id`（値 `visible-board-v1`）と `weights`。`weights` は `cleared_lines`、`aggregate_height`、`max_height`、`holes`、`covered_hole_cells`、`bumpiness`（同 L59〜72）。
- `summary` のキー（schema 4。旧版は同 L24〜70 にさらに攻撃量・T-Spin・パーフェクトクリア・B2B・最大コンボ・tick・判断時間・ピーク時の値があるが、未計測のため省く）: `total_placements`、`total_lines`、`game_overs`、`average_placements`、`average_lines`、`lines_per_placement`。
- `games` の各要素のキー（schema 4。旧版の同 L112〜162 から、未計測の攻撃量・T-Spin・パーフェクトクリア・B2B・最大コンボ・tick・ピーク時と平均の盤面指標・判断時間を省く）: `level`、`seed`、`placements`、`lines`、`lines_per_placement`、`game_over`、`reached_piece_limit`、`final_stack_height`、`final_holes`、`final_bumpiness`。
- 比較（`mode` は `comparison`）の最上位キー: `seed_start`、`game_count`、`max_pieces`、`evaluator`、`summary_by_level`、`levels`（[result.py](../../src/tetris/benchmark/result.py) L98〜113）。`levels` の各値は単独の形式。
- 重み掃引（`mode` は `weight-sweep`）の最上位キー: `level`、`seed_start`、`game_count`、`max_pieces`、`step_fraction`、`candidate_count`、`summary_by_candidate`、`candidates`（同 L123〜138）。`candidates` の各要素は `label`、`changed_weight`、`baseline_value`、`candidate_value`、`multiplier`、`report`（同 L312〜327）。`report` は単独の形式。
- 丸め: 割合と平均は小数 4 桁、`decision_seconds` は小数 6 桁。

### 対戦（`versus_benchmark_schema_version` = 1）

- 値は [versus_result.py](../../src/tetris/benchmark/versus_result.py) L6 の `VERSUS_BENCHMARK_SCHEMA_VERSION = 1`。`benchmark_schema_version` とは別のキーである。
- 最上位キー（`mode` は `cpu-versus`。[versus_result.py](../../src/tetris/benchmark/versus_result.py) L172〜187）: `versus_benchmark_schema_version`、`mode`、`level_a`、`level_b`、`seed_start`、`seed_count`、`mirrored_legs_per_seed`（値 2）、`max_pieces_per_player`、`summary`（`a` と `b`）、`legs`。
- `summary` の各競技者のキー（同 L125〜170）: `level`、`wins`、`losses`、`draws`、`total_placements`、`total_lines`、`total_attack`、`attack_per_placement`、`total_cancelled_garbage`、`total_garbage_received`、`t_spins`、`perfect_clears`、`max_combo`、`decision_calls`、`decision_ms_per_placement`、`mode_plan_counts`。`mode_plan_counts` のキーは `neutral`、`defense`、`pressure`。
- `legs` の各要素（同 L91〜107）: `seed`、`garbage_seed`、`mirrored`、`ticks`、`stop_reason`、`winner`、`a`、`b`。
- `a` と `b` の各要素（同 L41〜67）: `competitor`、`level`、`player`、`placements`、`lines`、`outgoing_attack`、`attack_per_placement`、`cancelled_garbage`、`garbage_received`、`t_spins`、`perfect_clears`、`max_combo`、`defeated`、`final_stack_height`、`final_holes`、`decision_calls`、`decision_seconds`、`decision_ms_per_placement`、`mode_plan_counts`。

### C++ 版 CLI の `--versus`（対戦1局）

- 要約: `kadoka_tetris_benchmark_cli --versus` は、同じ強さの CPU 2 人を [run_versus_autoplay](../../runtime/include/kadoka/tetris/runtime/versus_autoplay.hpp) で1局対戦させ、結果を JSON の1行で出す。
- 指定: `--strength`（easy・normal・hard、既定 easy）、`--seed`（既定 1）、`--max-pieces`（既定 100、両者の総ピース数の上限）、`--max-ticks`（任意。正の整数。経過 tick の上限。省略時は無制限）。`--games` とは同時に使えず、指定すると終了コード 2 になる。`--max-ticks` の 0 や不正な値も終了コード 2 になる。
- 出力のキー（この順）: `versus_benchmark_schema_version`（値 1）、`mode`（値 `cpu-versus`）、`level`、`seed`、`max_pieces`、`winner`（勝者のプレイヤー番号 0 または 1。引き分けは `null`）、`total_pieces`（両者の配置数の合計）、`outgoing_attack`（添字がプレイヤー番号の攻撃量の配列）、`ticks_used`（実際に進んだ経過 tick 数。両プレイヤーの行動時刻のうち大きい方。行動の終わり時刻（行動時刻＋行動間隔）が `max_ticks` を超える行動は始めないため、`max_ticks` を超えない）、`max_ticks`（指定された上限の整数。省略時は `null`）。
- 版: `versus_benchmark_schema_version` は 1 のまま据え置く。理由: `ticks_used` と `max_ticks` は項目の追加だけで、既存の項目の型と意味は変わらないため。
- 終了コード: 成功は 0、不正な引数は 2、実行時の例外は 1。
- 検査: [versus_autoplay_cli_test.cpp](../../tests_cpp/versus_autoplay_cli_test.cpp) が、キーの有無、値の範囲、同じ引数での出力の一致、不正な引数の終了コード 2、`--max-ticks` の上限と `null` の既定値を確かめる。

## C++ 版で実装する範囲

### 既存の C++ の部品で足りるもの

[CPU移植範囲.md](CPU移植範囲.md) の結論にある、攻撃量の算出（`attack_for_clear`）、T-Spin 判定（`is_t_spin_placement`）、盤面の占有取得、衝突判定、ミノの形状を使う。盤面指標は旧版の定義（[board_metrics.py](../../src/tetris/benchmark/board_metrics.py) L21〜55）に合わせて新規に書く。

### 実装の順序（提案）

1. 盤面指標（`stack_height`、`holes`、`bumpiness`）と、出力の型（schema 4 と schema 1 のキー）を作る。テストは本書の表の盤面指標の行で確認する。
2. 単独ゲームの実行器を作る。戦略（段階5）が必要なので、旧版と同じ操作列になるまでは、結果の一致を確認条件にしない。
3. 重み掃引を作る。単独の実行器と、候補の作り方（倍率と絶対幅）を移す。
4. 比較を作る。単独の実行器を 3 回呼ぶだけである。
5. 対戦を作る。C++ 側には `VersusSession` と `run_versus_autoplay` があるため、それを使う（[決定事項](#決定事項)）。座席を入れ替えた 2 leg は後から足す（[未確認の点](#未確認の点)）。
6. CLI を作る。既定値は上の表と同じにする。

### 後回しにする範囲

- T-Spin、コンボ、B2B、パーフェクトクリアによる攻撃量。旧版は実行中の値を集計する。[CPU移植範囲.md](CPU移植範囲.md) の段階4では、これらは false・0 として扱われており、旧版と一致しない。
- 横移動と回転キックを経由する配置候補、およびホールド。[CPU移植範囲.md](CPU移植範囲.md) の段階3の差分に記載されている。
- `runtime_bridge_benchmark.py` の移植。CPU ベンチマークとは別の計測であり、本書の範囲外とする。
- 判断時間（`decision_seconds`、`decision_ms_per_placement`）の値の一致。環境に依存するため、存在と値が 0 以上であることだけを確認する（提案）。
- `standard_cpu.json` の読込方式。[CPU移植範囲.md](CPU移植範囲.md) で「JSON 読込は依存の判断待ち」とされている。

## 移植の注意点

- 盤面の y 座標の原点と、可視行・隠し行の範囲を、旧版と C++ 版で揃える（[CPU移植範囲.md](CPU移植範囲.md) の「移植の注意点」）。
- 盤面指標は可視盤面（`BoardObservation`）を入力にする。C++ 側で隠し行を含めて数える場合は、旧版と結果が変わる。
- `GameState::is_t_spin` は現在の盤面に束縛されている。旧版の配置ごとの判定には使えない（[CPU移植範囲.md](CPU移植範囲.md) の注意点）。

## 旧版のテストの期待値

移植後に同じ期待値で確認する。数値は原文のままとする。

### `tests/test_cpu_benchmark.py`

| 行 | 項目 | 期待値 |
|----|------|--------|
| L18〜30 | 盤面指標。幅 3、高さ 5、`locked_cells` は `(0,2)`、`(0,4)`、`(1,4)` | `stack_height` 3、`holes` 1、`bumpiness` 3 |
| L32〜43 | `StandardCpuBenchmark("easy", max_pieces=3).run(game_count=1, seed=31)` | `placements` 3、`reached_piece_limit` 真、`tick_limit_reached` 偽、`decision_calls` > 0、`decision_seconds` ≥ 0.0 |
| L45〜61 | `StandardCpuBenchmark("easy", max_pieces=2).run(game_count=2, seed=40)` | 各 game の `seed` は `[40, 41]`、`benchmark_schema_version` は `BENCHMARK_SCHEMA_VERSION`、`mode` は `single-level`、`game_count` 2、`summary.total_placements` 4、`summary` に `decision_ms_per_placement` を含む、`profile.implementation_id` は `standard-visible-v5`、`profile.search_depth` 1、`evaluator.evaluator_id` は `visible-board-v1`、`evaluator.weights.holes` は -7.0 |
| L63〜72 | `VisibleBoardWeights(holes=-15.0, bumpiness=-0.05)`、`max_pieces=1`、`seed=42` | `weights.holes` は -15.0、`weights.bumpiness` は -0.05 |
| L74〜86 | `StandardCpuComparison(max_pieces=1).run(game_count=2, seed=60)` | `mode` は `comparison`、`levels` のキーは `{"easy", "normal", "hard"}`、`evaluator.evaluator_id` は `visible-board-v1`、各 level の seed は `[60, 61]`、`max_pieces` 1 |
| L88〜116 | CLI `--benchmark-cpu easy --benchmark-games 1 --benchmark-max-pieces 2 --benchmark-seed 50` | 終了コード 0、`level` は `easy`、`game_count` 1、`games[0].seed` は 50、`games[0].placements` は 2、`UserData/Config/standard_cpu.json` が作られる |
| L118〜157 | `standard_cpu.json` の `weights`: `cleared_lines` 3.0、`aggregate_height` -0.35、`max_height` -0.45、`holes` -20.0、`covered_hole_cells` -1.25、`bumpiness` -0.25。CLI `--benchmark-cpu easy --benchmark-max-pieces 1` | 終了コード 0、`evaluator.weights.holes` は -20.0 |
| L159〜187 | CLI `--benchmark-cpu all --benchmark-games 1 --benchmark-max-pieces 1 --benchmark-seed 70` | `mode` は `comparison`、`seed_start` 70、`summary_by_level` のキーは `{"easy", "normal", "hard"}`、各 level の `games[0].seed` は 70 |
| L189〜193 | `StandardCpuBenchmark("easy", max_pieces=0)`、`StandardCpuBenchmark("easy").run(game_count=0)` | `ValueError`。メッセージに `max_pieces`、`game_count` を含む |

### `tests/test_cpu_benchmark_combat_metrics.py`

| 行 | 項目 | 期待値 |
|----|------|--------|
| L8〜15 | `StandardCpuBenchmark("easy", max_pieces=4).run(game_count=2, seed=120)` | `BENCHMARK_SCHEMA_VERSION` は 3、`benchmark_schema_version` は 3 |
| L16〜25 | 各 game に `attack_generated`、`attack_per_placement`、`attack_per_line`、`t_spins`、`perfect_clears`、`back_to_back_clears`、`max_combo` を含む。`attack_generated` と `max_combo` は 0 以上 | 上記キーの存在と、0 以上 |
| L27〜37 | `summary.total_attack_generated` は各 game の `attack_generated` の合計。`summary.total_t_spins` は各 game の `t_spins` の合計。`summary` に `attack_per_placement`、`attack_per_line` を含む | 合計値の一致と、キーの存在 |

### `tests/test_cpu_versus_benchmark.py`

| 行 | 項目 | 期待値 |
|----|------|--------|
| L14〜32 | `StandardCpuVersusBenchmark("easy", "normal", max_pieces_per_player=1).run(game_count=1, seed=100)` | `legs` は 2 件。1 件目は `mirrored` 偽、2 件目は `mirrored` 真。両方の `seed` と `garbage_seed` は 100。1 件目は `a.player` 0、`b.player` 1。2 件目は `a.player` 1、`b.player` 0 |
| L34〜56 | `StandardCpuVersusBenchmark("hard", "hard", max_pieces_per_player=1).run(game_count=1, seed=101)` | `versus_benchmark_schema_version` は `VERSUS_BENCHMARK_SCHEMA_VERSION`、`mode` は `cpu-versus`、`mirrored_legs_per_seed` 2、`summary` のキーは `{"a", "b"}`。各 summary に `total_attack`、`total_garbage_received`、`decision_ms_per_placement` を含み、`mode_plan_counts` のキーは `{"neutral", "defense", "pressure"}` |
| L58〜65 | `StandardCpuVersusBenchmark("easy", "easy", max_pieces_per_player=1).run(game_count=2, seed=110)` | `legs` の seed は `[110, 110, 111, 111]` |
| L67〜96 | CLI `--benchmark-versus easy normal --benchmark-games 1 --benchmark-max-pieces 1 --benchmark-seed 120` | 終了コード 0、`mode` は `cpu-versus`、`level_a` は `easy`、`level_b` は `normal`、`seed_start` 120、`legs` は 2 件 |
| L98〜109 | CLI で `--benchmark-cpu easy --benchmark-versus easy hard` を同時に指定する | `SystemExit`（モードは排他） |
| L111〜113 | `StandardCpuVersusBenchmark("easy", "normal", max_pieces_per_player=0)` | `ValueError`。メッセージに `max_pieces_per_player` を含む |

### `tests/test_cpu_weight_sweep.py`

| 行 | 項目 | 期待値 |
|----|------|--------|
| L12〜30 | `StandardCpuWeightSweep("easy", max_pieces=1, step_fraction=0.25).run(game_count=1, seed=80)` | `candidates` は 13 件。1 件目の `label` は `baseline`。全候補の seed は 80。`holes:0.75x` の `baseline_value` は -7.0、`candidate_value` は -5.25。`holes:1.25x` の `candidate_value` は -8.75、`multiplier` は 1.25 |
| L32〜43 | `StandardCpuWeightSweep("easy", max_pieces=1, base_weights=VisibleBoardWeights(holes=0.0), step_fraction=0.2).run(game_count=1, seed=81)` | `holes:-step` の `candidate_value` は -0.2、`holes:+step` の `candidate_value` は 0.2、`holes:-step` の `multiplier` は `None` |
| L45〜55 | `StandardCpuWeightSweep("easy", max_pieces=1).run(game_count=1, seed=82)` | `mode` は `weight-sweep`、`candidate_count` は 13、`summary_by_candidate` に `baseline` を含む、`candidates[0].report.games[0].seed` は 82 |
| L57〜61 | `step_fraction` に 0.0、-0.1、1.1、`math.nan` を指定する | 各値で `ValueError`。メッセージに `step_fraction` を含む |
| L63〜90 | CLI `--benchmark-weight-sweep easy --benchmark-games 1 --benchmark-max-pieces 1 --benchmark-seed 90 --benchmark-weight-step 0.1` | 終了コード 0。`UserData/Logs/cpu-weight-sweep.json` に出力。`mode` は `weight-sweep`、`step_fraction` は 0.1、`candidate_count` は 13、`candidates[0].report.games[0].seed` は 90 |
| L92〜102 | CLI で `--benchmark-cpu easy --benchmark-weight-sweep easy` を同時に指定する | `SystemExit`（モードは排他） |

## 旧版テストの移植方針（monte carlo）

旧版の `tests/test_monte_carlo_planner.py`（3件）を C++ でどう移すかを定める。対象は `src/tetris/ai/monte_carlo_planner.py` の `MonteCarloPlanner` である。

### 旧版の内容

- `test_same_seed_and_observation_return_same_move`: 同じ seed と同じ観測で、`choose` の結果が一致する。
- `test_future_search_is_bounded_by_visible_next_queue`: 先読みは可視 NEXT の範囲に限り、選ばれた手の最後の行動は `hard_drop` である。
- `test_invalid_rollout_count_is_rejected`: `rollouts=0` の設定を `ValueError` で拒否する。

旧版の実装は `random.Random(seed)` でロールアウトの候補を選び、評価は旧版の `VisibleBoardEvaluator` を使う。C++ の評価器と旧版の評価器は別実装であり、乱数列も一致しない（[乱数streamと再現性.md](乱数streamと再現性.md) の「互換性」）。そのため、旧版と数値が一致することは求めない。

### 比較

| 方針 | 再現性 | テストの速さ | 旧版との一致 | 判定 |
|------|--------|--------------|--------------|------|
| (a) C++ の固定 seed の乱数で、同じ seed と観測に同じ手を返すことを確かめる。3件の契約を移す | 高い。同じ入力で同じ手を返すことを直接確かめる | 速い。テストの `rollouts` は 2〜3 である | 契約（同じ seed、先読みの上限、拒否）は一致する。数値は一致しない | 採用 |
| (b) 件数だけ確かめる（ロールアウト数、先読みの段数、拒否） | 低い。同じ手になるかは確かめない | 速い | 件数は一致するが、旧版の「同じ手」の契約を欠く | 不採用 |
| (c) 移植しない（未対応のまま） | なし | なし | なし。R42 の未着手を延ばす | 不採用 |

### 採用

(a) を採用する。理由は次の2行である。

1. 旧版の3件のうち、同じ seed の同じ手と先読みの上限は、C++ でも固定 seed で検証できる契約であり、数値の一致を求めなくても意味が残る。
2. 比較の3観点のうち、再現性と速さを満たし、旧版との一致は契約の水準で保つ。(b) は再現性を欠き、(c) は未対応を続ける。

### C++ の作業

採用した (a) で必要な作業は次のとおりである。

| 対象 | 種別 | 内容 |
|------|------|------|
| `core/include/kadoka/tetris/cpu_monte_carlo.hpp` | 新規 | 設定型 `MonteCarloSettings` と関数 `best_placement_monte_carlo` の宣言（[採用した API](#採用した-api) を参照）。結果は既存の `ScoredPlacement` を使う。設定の検証を含む |
| `core/src/cpu_monte_carlo.cpp` | 新規 | 候補ごとのロールアウトと平均報酬の計算。seed 付きの乱択で候補を選ぶ |
| `core/include/kadoka/tetris/placement_search.hpp`、`core/include/kadoka/tetris/reachable_placement.hpp`、`core/include/kadoka/tetris/board_evaluator.hpp`、`core/include/kadoka/tetris/board_scoring.hpp`、`core/include/kadoka/tetris/cpu_search.hpp`、`core/include/kadoka/tetris/random_stream.hpp` | 既存（参照のみ） | 落下先の候補、到達可能な配置、盤面評価、`ScoredPlacement`、用途別 seed を再利用する。変更は見込まない |
| `tests_cpp/monte_carlo_planner_test.cpp` | 新規 | 旧版の3件の契約を移す。同じ seed の同じ手、先読みの上限（最後の行動が `hard_drop`）、`rollouts=0` の拒否 |
| `CMakeLists.txt` | 既存（追記） | `kadoka_add_cpp_test` で `tests_cpp/monte_carlo_planner_test.cpp` を `kadoka_tetris_core` と組み合わせて登録する |

注意:

- 乱数は、既存の `core/include/kadoka/tetris/random_stream.hpp` の用途別 seed（`RandomPurpose::Planner`）を使う。採用の内容は「採用した API」の節のとおりである。
- 初版は Hold の候補を含めない。旧版の `used_hold` と Hold の判断は、[CPU_Hold判断.md](CPU_Hold判断.md) の仕様が固まってから扱う（R39 と関連）。
- 観測の型（C++ の可視観測）の具体的なファイル名は未確認である。実装時に確認する。
- 実装後は、本書の対応表（`test_monte_carlo_planner.py` の行）と [C++移行の残作業.md](C++移行の残作業.md) の R42 を更新する。

## モンテカルロ移植の API

旧版の `MonteCarloPlanner`（`src/tetris/ai/monte_carlo_planner.py`）を C++ へ移す API を1案に決めます。旧版の内容は、読んだ関数名を添えて記します。

- 実装状況: 実装済み（`core/src/cpu_monte_carlo.cpp`、テスト `tests_cpp/monte_carlo_planner_test.cpp` の5件が合格）。旧版の `spawn_y` は確定（既定 -2 で、状態の y=0 に当たる）。旧版との不一致は、重複排除（旧版は O の回転 1〜3 が残る）、列挙順（旧版は BFS 順）、候補集合（隠し行の扱い）である。Hold は未対応。

### 旧版の入出力

- 公開関数: `MonteCarloPlanner.choose(observation)`。入力は `PlayerObservation` で、使うのは `current_piece`、`next_pieces`、`hold_piece`、`board`（`locked_cells`、`width`、`height`）です。
- 設定: `MonteCarloSettings`（`rollouts` 既定 8、`rollout_width` 既定 2、`max_visible_future` 既定 3、`seed` 既定 0、`discount` 既定 0.5）。`__post_init__` で範囲を検証し、違反は `ValueError` です。
- 出力: `MonteCarloPlannedMove`（`rotation`、`x`、`score`、`actions`、`used_hold`）。`actions` は `placement.actions` の末尾に `hard_drop` を含み、Hold を選んだ時だけ先頭に `hold` を付けます。
- 根の候補: `_root_options` が現在のミノを返し、`_reachable_placements` が到達可能な配置を列挙します。出発点は `x = (width - 4) // 2`、`y = self.spawn_y`、回転 0 です。
- 候補の点: 即時点（`placement.cells` を `evaluator.score` で評価し、消去行数を含む）に、`discount` × ロールアウトの平均を足します。
- ロールアウト: `_rollout` が `_drop_placements` の候補を評価の降順に並べ、先頭 `rollout_width` 個から `rng.choice` で1個選びます。候補が無い段は `-1000000 × discount^段` を返して打ち切ります。
- 乱数: `choose` の中で1つの `random.Random(seed)` を全候補・全ロールアウトで共有します。

### 比較する案

| 案 | 内容 | 利点 | 欠点 |
|----|------|------|------|
| A | `cpu_search` と同じ形の純関数。盤面・操作中ミノ・次のミノ・重み・設定を受け、`std::optional<ScoredPlacement>` を返す | `best_placement` と `best_placement_lookahead` と入出力が同じ。観測型が要らない | 行動列は呼び出し側で `placement_to_actions` を使って作る。Hold は返さない |
| B | 独立した planner。`MonteCarloPlanner(weights, settings)` を作り、`choose(board, current, next)` で行動列を含む結果を返す | 旧版の class の形に近い。設定の検証を生成時に1回で行える | 内部に状態を持たないため（seed は設定に含まれる）、クラスにする利点が薄い。行動列を作るため出発点の `ActivePiece` を組む依存が増える |
| C | 観測型を受け取る `choose(observation)` | 旧版の `choose(observation)` の形を保てる | C++ に観測型が無い（`core/include` を検索して見つからなかった）ため、型の新設が要る。観測の範囲の判断が広がる |

### 採用した API

案 A を採用します。理由は次の3行です。

1. `best_placement` と `best_placement_lookahead` と同じ入出力のため、CPU の判断の呼び出し側を変えずに差し替えられます。
2. 観測型を新設せずに済み、C++ の盤面と次のミノの列だけで決まります。
3. 乱数は用途別 seed から候補とロールアウトの番号ごとに導くため、候補の処理順に依らず、同じ入力で同じ手になります。

ヘッダ `core/include/kadoka/tetris/cpu_monte_carlo.hpp`（新規）に次を宣言します。

```cpp
struct MonteCarloSettings {
    int rollouts{8};            // ロールアウト数。1〜10000
    int rollout_width{2};       // ロールアウトで選ぶ上位候補の幅。1以上
    int max_visible_future{3};  // 先読みする次のミノの数の上限。0以上
    std::uint64_t seed{0};      // 乱数の root seed
    double discount{0.5};       // 割引率。0以上1以下
};

[[nodiscard]] std::optional<ScoredPlacement> best_placement_monte_carlo(
    const Board& board, PieceType current, const std::vector<PieceType>& next,
    const BoardWeights& weights, const MonteCarloSettings& settings);
```

- 引数: `board` は配置先の盤面で、変更しません。`current` は操作中のミノ、`next` は先頭から順に並べた次のミノの列です。先読みに使うのは先頭 `min(max_visible_future, next.size())` 個です。`weights` は盤面評価の重み、`settings` は上の設定です。
- 戻り値: 評価点が最も高い候補と評価点の組（既存の `ScoredPlacement`）。置ける候補が無ければ `std::nullopt` です。旧版は `ValueError` を送出しますが、`cpu_search` に合わせます。
- エラー: `settings` の範囲違反は `std::invalid_argument` とし、メッセージに項目名を含めます。未知のミノ種別は列挙関数から伝播します。
- 副作用: なし。`board` は変更せず、評価用の盤面はコピーで作ります。
- 処理:
  1. `settings` を検証します。
  2. 根の候補を `enumerate_reachable_placements(board, current, (board.width - 4) / 2, 0)` で得ます。出発点の `y` は 0 とします。旧版の既定 `spawn_y=-2` は状態の y=0 に当たるため一致します（「未確認」の節の `spawn_y` の項を参照）。
  3. 候補ごとの即時点は、候補を固定して `clear_full_rows` した盤面の `score_board` に、消去行数 × `weights.cleared_lines` を足した値とします。`score_board` は消去行数を 0 として評価するため、この加点が必要です。
  4. ロールアウト `r`（0 から `rollouts - 1`）は、候補番号 `i` とあわせて `item_index = i × rollouts + r` とし、`item_seed = derive_item_seed(settings.seed, RandomPurpose::Planner, item_index)` で seed を得ます。段 `s` では `enumerate_hard_drop_placements` で候補を列挙し、即時点と同じ式で評価して降順に安定ソートします。先頭 `min(rollout_width, 件数)` 個から `derive_bounded_value(item_seed, s, k)` で1個選び、その盤面を次の段の盤面とします。
  5. 候補が無い段では、それまでの合計に `-1000000 × discount^s` を足して打ち切ります（旧版の `_rollout` と同じ）。
  6. 候補の点は「即時点 + discount ×（全ロールアウトの合計 ÷ rollouts）」です。最大の候補を選び、同点は先に列挙したものを残します。
- 乱数: `core/include/kadoka/tetris/random_stream.hpp` の `RandomPurpose::Planner`、`derive_item_seed`、`derive_bounded_value` を使います（名前は同ファイルの宣言で確認済み）。`derive_raw_value` は直接使いません。

### 旧版との差（意図的）

- 乱数列と数値は旧版と一致しません（[乱数streamと再現性.md](乱数streamと再現性.md) の「互換性」と、上の「採用」の節）。移すのは契約（同じ seed と入力で同じ手、先読みの上限、拒否）です。
- Hold は初版では扱いません（「C++ の作業」の注意を参照）。

### 未確認

- 旧版の `spawn_y` の値: 確定。旧版 `VisiblePlacementPlanner.__init__` の既定 `spawn_y=-2` を、`MonteCarloPlanner` が未指定のまま使う。`visible_board_observer.py` は状態の y から `hidden_rows` を引いて可視座標にするため、可視の -2 は状態の y=0 に当たり、C++ の y=0（`board.hpp` の「隠し行を含む上端を0」）と一致する（前提: 隠し行数 2。旧版の docstring の記述による）。ただし旧版は最終セルの y が負（隠し行）の配置を捨て（`_reachable_placements`、`_drop_placements`）、C++ の列挙は捨てないため、候補の集合は不一致。
- 旧版の `_drop_placements` の重複排除と同点の扱い: 不一致。旧版は `seen_shapes` で回転ごとの形のタプル（順序を含む）を比べるため、O の回転 1〜3 も残り、同じセル集合が重複する（`ActivePiece.cells` の確認による）。C++ の `enumerate_hard_drop_placements` は最終セル集合で1つにする。同点で先の回転を残す点、ロールアウトの `sorted(reverse=True)`（旧）と `stable_sort`（C++）の入力順（回転 0〜3、x 昇順）は一致する。評価関数の同値性（旧 `evaluator.score` と C++ の `score_board` + 消去加点）は未確認。
- 旧版の `_reachable_placements` の列挙順と同点の扱い: 不一致。旧版は BFS の発見順（`placements` 辞書の挿入順）で、キーは（セル集合、rotation % 4、last_rotation）。C++ は（x, y, rotation）の昇順で、キーはセル集合のみ。根の候補は厳密に高い時だけ更新するため、同点では旧版が先に発見した配置、C++ は（x, y, rotation）が最小の配置を残す。
- 観測から `board`、`current`、`next` を取り出す手順。C++ の観測型は見つかっていません。
- ロールアウト数を 10000 まで上げた時の実行時間。

## 決定事項

C++ 版 CLI の `--versus`（対戦1局）の仕様を次のとおり決める。根拠は `app/benchmark/main_benchmark.cpp` の実装と、その検査（`tests_cpp/versus_autoplay_cli_test.cpp`）である。

1. 引数: `--versus` は値を取らない指定。`--strength`（easy・normal・hard、既定 easy）、`--seed`（既定 1）、`--max-pieces`（既定 100、両者の総ピース数の上限）と組み合わせる。`--games` と同時に指定すると終了コード 2。`--help` と `-h` は使い方を出す。
   - 理由: `parse_args` と `usage_text` が既にこの形で実装され、CLI の検査で確かめられている。
2. 出力: 標準出力に JSON を1行出す。キーの順は「C++ 版 CLI の `--versus`」の節のとおり。旧版の `legs` と `summary` は出さず、停止理由（`stop_reason`）と判断時間も出さない。
   - 理由: `versus_report_to_json` が1行の形式だけを出している。
3. 局の組み立て: 1局だけ実行し、座席は入れ替えない。プレイヤー0の盤面の seed は `seed`、プレイヤー1は `seed + 1000`、おじゃまの穴列の seed は `seed`。両者の強さは同じ。
   - 理由: `run_versus_autoplay`（`runtime/include/kadoka/tetris/runtime/versus_autoplay.hpp`）の仕様と実装がこの規則である。SDL の対戦も同じ規則を使う（[SDL2画面設計.md](SDL2画面設計.md) の決定事項2）。
4. 勝者: 片方だけが敗北したら、もう片方が勝者（`winner` は勝者の番号）。両者が敗北した場合と、両者が生存した場合（上限到達を含む）は `null`。
   - 理由: `decide_versus_winner` の定義がこの規則である。
5. 終了コード: 成功は 0、不正な引数は 2、実行時の例外は 1。
   - 理由: `main` と `run_versus_cli` の実装。
6. 旧版との違い: C++ 版は強さを1つだけ受け取り、上限は両者の総ピース数で数える。旧版の `level_a`、`level_b`、`max_pieces_per_player` は使わない。
   - 理由: 依頼で、既に実装済みの形を正とした。

## テストの対応

### 要約

- 目的: 旧版（Python）の CPU 関連テストと、C++ 版のテストの対応を示し、対応していない箇所を明記する。
- 対象: 探索、評価、Hold、攻撃、対戦に関わる `tests/*.py`（18 ファイル、`def test_` の合計 89 件）。AI バックエンド通信、ネイティブ ABI、学習、画面のテストは対象外とする。
- 結果: 対応済み 3 ファイル、部分 10 ファイル、未対応 4 ファイル、除外 1 ファイル。未対応の一覧は「次に書く C++ テスト」の節に優先度の順で置く。

### 確認方法と状態の定義

- 旧版: `tests/*.py` の `def test_` の名前で件数を数えた（正確な件数）。
- C++ 版: `CMakeLists.txt` の `kadoka_add_cpp_test` と `add_test` の登録を確認した。`tests_cpp/*.cpp` は全て登録済みである。各ファイルの `main` の責務コメントと `assert` の文脈を読み、関数名または検証の観点で対応を決めた。`assert` の件数は概数である。
- 状態: 対応済み は、旧版と同じ観点の期待値を C++ テストが確かめるもの。部分 は、一部の観点だけを確かめるもの。未対応 は、対応する C++ テストが無いもの、または対応を確かめられなかったもの。

### 対応表

| 旧版のテスト | 件数 | 対象 | C++ の対応テスト | 状態 | 備考 |
|--------------|------|------|-----------------|------|------|
| `tests/test_attack.py` | 2 | 攻撃表（`test_clear_table_and_combo`）、相殺（`test_cancel`） | `tests_cpp/attack_rules_test.cpp`（`main`。責務コメントに「Python の攻撃表・相殺テストと同じ期待値」）。`assert` 約26件 | 対応済み | 同じ期待値で確認している |
| `tests/test_game_state.py` | 2 | Hold（`test_hold_once_per_piece`）。移動と回転（`test_move_rotate_drop_locks`）は CPU の範囲外 | `tests_cpp/game_state_test.cpp`（`main` の hold 関連の `assert`、L29〜38） | 対応済み | Hold の1件だけを対象にする |
| `tests/test_ai.py` | 2 | 旧版の `HeuristicEvaluator`（空盤面は 0、消去行を加点） | 対応する名前は無い。`tests_cpp/board_evaluator_test.cpp` は C++ の `BoardEvaluator` を対象にする | 未対応 | 旧版の評価器に当たる部品が C++ に無い |
| `tests/test_kadoka_ai.py` | 5 | 速度倍率、seed による変動、平らな面の優先、`choose` の契約 | 対応する C++ テストは無い。`tests_cpp/lookahead_search_test.cpp` は先読みと `best_placement` の照合だけで、平らな面と seed の検証は grep（`flat`、`seed`）で見つからなかった。旧版の `KadokaPreferenceEvaluator` に当たる C++ の部品も無い | 除外 | 旧版の Kadoka 独自評価（`KadokaPreferenceEvaluator`、seed による変動）の仕様。C++ に移さない。理由は下の「kadoka_ai の判断」 |
| `tests/test_monte_carlo_planner.py` | 3 | 同じ seed と観測で同じ手、NEXT の範囲で先読み、ロールアウト数の検証 | 無し | 未対応 | モンテカルロ探索は未着手（`docs/機能説明/C++移行の残作業.md` の R42） |
| `tests/test_reachable_placement_search.py` | 5 | ミノ形状、O の左右の壁への到達、spawn の不正値、計画操作の再生、降下後の移動 | `tests_cpp/reachable_placement_test.cpp`（`main`。包含、盤面不変、出発点不正、順序）、`tests_cpp/cpu_reachable_search_test.cpp`（`main`。`best_placement_reachable`）、`tests_cpp/cpu_action_runner_test.cpp`（`placement_to_actions`） | 部分（検証名の確認済み） | 確認済み: O の壁への到達（`reachable_placement_test.cpp` の `main` で、全種類のハードドロップ候補が到達集合に含まれることを確かめた。O の両端を含む）。未確認: ミノ形状（旧版の `_piece_cells` と `ActivePiece::cells` の比較に当たる検証は見つからなかった）。未対応: 計画操作の再生（`cpu_action_runner_test.cpp` は盤面に適用して確かめていない）。 |
| `tests/test_standard_cpu.py` | 7 | 探索強度のプロファイル、穴の罰、計画の共通操作、Hold の選択、空の Hold で NEXT を使う、行動間隔、共通入力ルータ経由の1手 | `tests_cpp/cpu_controller_test.cpp`（`test_easy_profile`、`test_hard_profile`、`test_hold_chosen_when_held_is_better`、`test_hold_empty_uses_next_front`）、`tests_cpp/cpu_action_runner_test.cpp`（行動間隔の tick の `assert`）、`tests_cpp/board_evaluator_test.cpp`（`main` の「one hole」「two holes」。穴 1 つと 2 つの期待値で、穴の減点を確かめる） | 部分 | Hold の選択と空の Hold は対応済み。入力ルータ経由の1手は、対応する C++ テストが無い |
| `tests/test_standard_cpu_config.py` | 5 | 既定の重み、カスタム重み、未知の項目・欠落・非有限値の拒否 | `tests_cpp/cpu_config_test.cpp`（`is_rejected`、`main` の既定往復、カスタム読込、検証違反の拒否）、`tests_cpp/cpu_weights_test.cpp`（`main` の既定一致と単一項目の変化） | 対応済み | 既定、カスタム、未知の項目、欠落（`"bumpiness"` の無い入力）、非有限値（`1e999`）の5件を確かめた |
| `tests/test_visible_attack_planner.py` | 14 | 可視の攻撃配置、T-Spin 準備、パーフェクトクリア準備、攻守の重み、既定の planner | `tests_cpp/attack_planner_test.cpp`（`main`。消去行数、攻撃量、盤面不変）、`tests_cpp/tspin_readiness_test.cpp`（`expect_attack`）、`tests_cpp/perfect_clear_readiness_test.cpp`（`main`。`assert` 約14件）、`tests_cpp/cpu_readiness_selection_test.cpp`（`test_mode_weights`、`test_defense_ignores_perfect_clear`、`test_negative_inputs`）、`tests_cpp/versus_mode_test.cpp`（`test_mode_weights`） | 部分 | 未確認: 既定 planner が PC 準備版を使うこと（`cpu_weights_test.cpp` は既定の重みの一致を見るが、planner の型は見ていない）。未対応: 隠し行を占有行と見なさないこと（C++ に隠し行の検証は見つからなかった）、有限値の重み検証（planner の非有限値を拒否する検証は見つからなかった。`cpu_config_test.cpp` の `1e999` は設定の読込） |
| `tests/test_versus_cpu.py` | 6 | 攻守モードの判定（中立、防御、圧力）、防御の優先、重みの変化、対戦の観測の作成 | `tests_cpp/versus_mode_test.cpp`（`test_mode_boundaries`、`test_mode_weights`、`test_scale_board_weights`）、`tests_cpp/cpu_controller_test.cpp`（`test_defense_scales_weights`、`test_neutral_equals_base`） | 部分（検証名の確認済み） | 確認済み: 防御の優先（`versus_mode_test.cpp` の「defense and pressure -> defense」の期待値が、旧版 `test_defense_has_priority_over_pressure` と同じ観点）。未対応: 対戦の観測の作成（C++ に対応する検証は無い。`observation_test.cpp` は禁止項目の `static_assert` だけ） |
| `tests/test_visible_versus_observation.py` | 3 | 対戦の可視観測（表示の状態とおじゃまゲージ、内部値の非公開、ゲージ値の検証） | 対応する検証を確認していない（`tests_cpp/observation_test.cpp` は存在する） | 未対応 | 確認が済むまで未対応とする |
| `tests/test_combat_events.py` | 6 | T-Spin のロックイベント、回転後の横移動による T-Spin の無効化、コンボ・B2B・PC の追跡、攻撃表、ロックからの攻撃、同時攻撃の相殺 | `tests_cpp/versus_session_test.cpp`（`main`。責務コメントの「ロックから攻撃、同時攻撃の相殺、同じ seed の穴列」）、`tests_cpp/attack_context_test.cpp`（コンボと B2B の語を含む）、`tests_cpp/versus_attack_pipeline_test.cpp`（`execute_candidate`） | 部分 | 未対応: T-Spin のロックイベントの正規化（`t_spin`、`lines` などの値）と、回転後の横移動による無効化。`tests_cpp/game_state_test.cpp` のロック検証は `lock_id` と `piece` だけで、`t_spin` は見ていない |
| `tests/test_garbage.py` | 6 | 盤面へのおじゃま追加、はみ出し、保留の待機、同じ seed の穴列、相殺 | `tests_cpp/core_board_test.cpp`（`add_garbage`）、`tests_cpp/game_state_test.cpp`（`add_garbage` の溢れ）、`tests_cpp/versus_session_test.cpp`（保留、同じ seed、相殺） | 部分（検証名の確認済み） | 確認済み: 盤面の上への押し出し（`core_board_test.cpp` の `add_garbage` は、押し出して溢れると戻り値が true になることを `Board(4, 2, 0)` で確かめる。旧版 `test_board_reports_cells_pushed_above_top` の期待値と同じ観点）。押し出した量の数値は旧版も確かめていない |
| `tests/test_versus.py` | 2 | 2人の対戦で攻撃が相手に積まれる。2人未満は拒否 | `tests_cpp/versus_session_test.cpp`（`main`。責務コメントに「Python の versus テストと同じ期待値」） | 部分 | 未対応: 2人未満の拒否。C++ の `VersusSession` は 2 つの `GameState` を取る（`versus_session.hpp`）ため、1人の入力は型上作れず、対応するテストも無い（`throws_invalid_argument` は攻撃の入力の検証で使われている） |
| `tests/test_cpu_benchmark.py` | 9 | 盤面指標、単独の実行、複数 seed の集計、重みの記録、3 level の比較、CLI の JSON、`standard_cpu.json` の重み、CLI の全 level 比較、不正な上限 | `tests_cpp/benchmark_metrics_test.cpp`（`main`。高さ 3、穴 1、凹凸 3）、`tests_cpp/benchmark_runner_test.cpp`（`main`。決定性、上限、ゲームオーバー、不正な上限の拒否）、`tests_cpp/benchmark_report_test.cpp`（schema 4 のキーと順序）、`tests_cpp/cpu_config_test.cpp`、`tests_cpp/versus_autoplay_cli_test.cpp`（`test_existing_mode_unchanged`） | 部分 | 対応済みは盤面指標と不正な上限の2件。複数 seed の集計、3 level の比較、重みの記録、CLI の全 level 比較は未対応 |
| `tests/test_cpu_benchmark_combat_metrics.py` | 1 | 1ゲームの攻撃量、T-Spin、PC、B2B、最大コンボの項目、`summary` の合計 | `tests_cpp/benchmark_report_test.cpp`（`test_omits_unmeasured_keys`、`test_nested_key_order`、`attack_per_line` を含む） | 部分 | 項目の存在は一部だけ確認した。未対応: `summary` の合計の一致（`benchmark_report_test.cpp` は `total_attack_generated` などのキー順だけを見て、値の合計は見ていない） |
| `tests/test_cpu_versus_benchmark.py` | 6 | 座席を入れ替えた2 leg、対戦の JSON、seed 範囲の再現、CLI の JSON、モードの排他、不正な上限 | `tests_cpp/versus_autoplay_test.cpp`（`test_winner_rule`、`test_determinism`、`test_piece_limit_bound`、`test_invalid_limit`）、`tests_cpp/versus_autoplay_cli_test.cpp`（`test_json_keys`、`test_same_args_same_output`、`test_invalid_args_exit_two`、`test_help_mentions_versus`） | 部分 | 座席の入れ替え、seed 範囲の連続性、`summary` の集計（`total_garbage_received`、`mode_plan_counts`）は未対応。C++ CLI のオプションは旧版と異なる（`--strength`、`--games`） |
| `tests/test_cpu_weight_sweep.py` | 6 | 基準と候補（13件）、重み 0 の絶対幅、`step_fraction` の検証、CLI の既定出力、モードの排他 | 無し（`sweep` を含む C++ テストは無い） | 未対応 | 重み掃引は C++ に実装も検証も無い |

件数の注記: `test_game_state.py` は Hold の1件だけを数えた。件数の合計 89 は `def test_` の数で、正確である。`assert` の件数は概数である。

### 集計

| 状態 | ファイル数 | 該当 |
|------|-----------|------|
| 対応済み | 3 | `test_attack.py`、`test_game_state.py`（Hold）、`test_standard_cpu_config.py` |
| 部分 | 10 | `test_reachable_placement_search.py`、`test_standard_cpu.py`、`test_visible_attack_planner.py`、`test_versus_cpu.py`、`test_combat_events.py`、`test_garbage.py`、`test_versus.py`、`test_cpu_benchmark.py`、`test_cpu_benchmark_combat_metrics.py`、`test_cpu_versus_benchmark.py` |
| 未対応 | 4 | `test_ai.py`、`test_monte_carlo_planner.py`、`test_visible_versus_observation.py`、`test_cpu_weight_sweep.py` |
| 除外 | 1 | `test_kadoka_ai.py`（期待値が独自重みと crc32 に依存するため。「kadoka_ai の判断」の節） |

### kadoka_ai の判断

- 結論: 除外する。`tests/test_kadoka_ai.py` の5件は C++ に移さず、C++ の対応テストも作らない。対応表の状態は「除外」とする。
- 旧版の中身（読んだ箇所）: `KadokaAI`（[kadoka_ai.py](../../src/tetris/ai/kadoka_ai.py)）は `PlacementPlanner` に `KadokaEvaluator` を渡すだけの包装である。`speed_multiplier`（既定 0.4）は `__init__` で保持するだけで、`choose` は `planner.choose` を呼ぶ。`src` の他の場所では参照されない。`KadokaEvaluator.score`（[kadoka_evaluator.py](../../src/tetris/ai/kadoka_evaluator.py)）は、基本評価の 0.35 倍、`KadokaPreferenceEvaluator.score`（[kadoka_preference.py](../../src/tetris/ai/kadoka_preference.py)、独自の重み 7 項目）、`_variation_score` の和である。変動は `_board_seed` の `zlib.crc32` で作る。
- 比較:

| 案 | 内容 | 移す場合に必要な単位 | 判定 |
|----|------|----------------------|------|
| 移す | 独自の重みの評価器を C++ に作り、crc32 の変動を再現する | 評価器（`KadokaPreferenceEvaluator` の 7 項目）、変動（crc32 の C++ 実装。旧版と同じ値にはならない）、`best_placement` への接続、テスト5件 | 不採用 |
| 除外 | C++ に移さない。Kadoka の評価軸は Issue #9（キャラクターAI「かどか」）の設計で決める | なし | 採用 |

- 理由（3 行）:
  1. 5件の期待値（平らな面の優先、同じ盤面の変動の安定）は独自の重みと crc32 の変動に依存する。C++ の `BoardEvaluator` は標準 CPU の重みで動くため、同じ期待値は出ない。移すには評価軸の設計が要り、CPU 移植の範囲を超える。
  2. 速度倍率は保持されるだけで、`choose` にも他の `src` にも使われない。移す振る舞いが無い。
  3. `choose` の契約（最後の行動が `hard_drop`）は Kadoka 固有ではなく、標準の `PlacementPlanner` の契約である。
- 再検討の条件: Issue #9 で Kadoka の評価軸が設計され、C++ の評価器として採用されたとき。その時点で「移す」の単位を作り直す。

### 次に書く C++ テスト

優先度の順に並べる。1 件ずつ、旧版の該当テストの期待値を移してから実装する。

1. 対戦ベンチマークの座席入替（2 leg、同じ seed、`mirrored` の真偽）と、seed 範囲の連続性。旧版の `tests/test_cpu_versus_benchmark.py` の L14〜32、L58〜65 に当たる。対戦の公平性を確かめる中心の検証である（案: `tests_cpp/versus_benchmark_legs_test.cpp`）。
2. 単独ベンチマークの複数 seed の集計と、3 level の比較（同じ seed 範囲）。`tests/test_cpu_benchmark.py` の L45〜61、L74〜86 に当たる。
3. 重み掃引の全6件。基準と候補の作り方（倍率と絶対幅）、`step_fraction` の検証、候補数 13 を確かめる（案: `tests_cpp/weight_sweep_test.cpp`）。
4. 旧版の評価器に当たる部品の検証（空盤面は 0、消去行で加点）。`tests/test_ai.py` の2件。移植の要否を先に決める。
5. T-Spin のロックイベントの正規化と、回転後の横移動による T-Spin の無効化。`tests/test_combat_events.py` の2件。攻撃量に直結する。
6. 既定の planner が PC 準備版を使うこと、隠し行を占有行と見なさないこと、有限値の重み検証。`tests/test_visible_attack_planner.py` の L44、L72、L239 に当たる。
7. 対戦の観測の作成。`tests/test_versus_cpu.py` の `test_controller_builds_visible_versus_observation`、`tests/test_visible_versus_observation.py`（3件）。防御の優先は `versus_mode_test.cpp` で確認済み。
8. 2人未満の `VersusSession` の拒否は、C++ の型（2 つの `GameState` を取る）で表せるかを先に決める。`tests/test_versus.py` の L7。
9. `summary` の合計の一致（`total_attack_generated` など）。`tests/test_cpu_benchmark_combat_metrics.py`。
10. 共通入力ルータ経由の1手。`tests/test_standard_cpu.py` の L130。C++ に入力ルータのテストが無い。
11. モンテカルロ探索（3件）。R42 は未着手で、仕様の判断が要る。後回しにする。
12. Kadoka AI の速度倍率と seed による変動（5件）は除外する。期待値が独自重みと crc32 の変動に依存するため、C++ のテストは作らない（「kadoka_ai の判断」の節）。

## 未確認の点

- `src/tetris/cpu/` の中身（戦略、探索、準備度、観測の受け渡し）は読んでいない。旧版の既定値はファイル名と定数の検索で確認しただけである。
- `runtime_bridge_benchmark.py` は冒頭と関数の一覧だけを読んだ。本書の対象外とした。
- `tests/test_runtime_bridge_benchmark.py`、`tests/test_standard_cpu.py`、`tests/test_standard_cpu_config.py`、`tests/test_versus_cpu.py` は読んでいない（依頼の対象外）。
- `load_standard_cpu_config` と `standard_cpu.json` のスキーマは読んでいない。テストに出る `"version": 1` と `weights` の 6 項目だけを確認した（[test_cpu_benchmark.py](../../tests/test_cpu_benchmark.py) L124〜136）。
- C++ 側は対戦に関係するヘッダ（`versus_session.hpp`、`versus_autoplay.hpp`）と `main_benchmark.cpp` だけを読んだ。他の部品は [CPU移植範囲.md](CPU移植範囲.md) の記述を根拠にした。
- C++ の対戦は1局だけで、座席を入れ替えた 2 leg を持たない（[決定事項](#決定事項) 3）。2 leg を追加する時期と方法は未確認。
- 旧版の `--benchmark-versus` の 2 レベル指定と、1人あたりの上限（`max_pieces_per_player`）を、C++ の `--strength` と総数の上限へどう対応させるかは未確認。旧版の CLI の形を残すかは決めていない。
- 対戦の勝敗は `_winner_player`（[standard_cpu_versus_benchmark.py](../../src/tetris/benchmark/standard_cpu_versus_benchmark.py) L228〜234）の定義だけに基づく。`VersusSession::outcome`（上限到達と同時敗北を `draw`、未決定を `undecided` とする）はこの規則に合わせて追加したが、時間切れ（tick 上限）は判定しない。時間切れは `run_versus_autoplay` の `max_ticks` で判定し、経過 tick（両プレイヤーの行動時刻の大きい方）が上限に達して決着しなければ引き分けとする（既定は無制限）。

## 変更履歴

- 2026-12-23: 初版。旧版のベンチマークとテストの期待値から作成。
- 2026-12-24: C++ 版 CLI の `--versus` の仕様を「決定事項」に追加。対戦の未確認の点を更新。
- 2026-12-27: `run_versus_autoplay` に tick 上限（`max_ticks`、既定は無制限）を追加した。上限に達して決着しなければ引き分けとする。
- 2026-12-27: 対応表の「未確認」8 件を C++ テストの検証内容と照合した。確認済み 3 件（`test_reachable_placement_search.py`、`test_versus_cpu.py`、`test_garbage.py`）、未対応 1 件（`test_kadoka_ai.py`）、未確認のまま 1 件（`test_visible_attack_planner.py` の既定 planner）。残る 3 件は部分のまま、未対応の項目を備考に記した。
- 2026-12-27: 対戦の勝敗判定を `kadoka::tetris::decide_winner_by_defeat`（core）へ統一した。`VersusSession::winner` と `outcome`、runtime の `decide_versus_winner` はこれを呼ぶ。挙動は変えない。
- 2026-12-28: S15: versus ベンチマーク JSON に `ticks_used` と `max_ticks` を追加し、テストを追加した。
- 2026-12-28: S18: SDL の対戦で、tick 上限を画面側から渡し、時間切れを DRAW として到達させた。上限は 100 ピース（ベンチの既定と揃えた）。
- 2026-12-28: S19: SDL の対戦で、上限到達時に DRAW を表示するようにし、DRAW が出る条件をテスト 2 件で固定した。
- 2026-12-28: S22: versus の tick 上限を超える行動を始めないようループの判定を直し、`ticks_used <= max_ticks` をテスト 3 件で確かめた。
- 2026-12-28: S25: `VersusSession::outcome` の境界（上限到達と同時敗北の `draw`、未決定の `undecided`）をテストで確かめた。
- S36: TETR.IO の落下間隔とリセット上限の出典を新しい資料で探した。一次資料は見つからず、未確認と記録した。
- S37: 同点順を 2 件のテストで固定し、旧版（BFS 順）との不一致を明記した。
- S38: CI の quality ジョブに pip 26.2.2 の工程を追加した。
- S39: 未検証の値の索引（19 件）を作り、目次に追加した。
- S40: 残作業 57 件を実装と照合した（完了 23・部分 26・未着手 6・未確認 2）。コードは変えていない。
- S41: work_stock.py に、完了した行の数を表示する出力を加えた（テスト 2 件）。
- S42: 人間対 CPU の確認手順を runbook として設計書に書いた。実機未確認と明記した。
- S43: 対戦の tick 上限と SDL の上限（100 ピース）の根拠を書いた。確定は Fatigue のみ、100 ピースと tick は仮定と明記した。

## ランタイムのベンチマーク CLI の項目対応（R55）

ランタイムのベンチマーク CLI（`kadoka_tetris_runtime_benchmark`、[headless_runtime_benchmark.cpp](../../benchmarks_cpp/headless_runtime_benchmark.cpp)）の出力の 1 行 JSON の項目を、Python 版の対応項目と比べる。C++ の契約は [runtime_benchmark_cli_test.cpp](../../tests_cpp/runtime_benchmark_cli_test.cpp) が定める。Python 版は [runtime_bridge_benchmark.py](../../src/tetris/benchmark/runtime_bridge_benchmark.py) の `python_result` が出す項目である。この Python 版は `native_result` で上の C++ CLI を起動して結果を読むため、両者は同じ入力（seed、games、ticks、warmup、repeats）で比べられる。

| C++ の項目 | Python 版の対応項目 | 差分 |
|------------|----------------------|------|
| `scope`（値 `native_headless_baseline`） | `scope`（値 `python_ctypes_bridge_serial` または `python_ctypes_bridge_batched`） | 値が違う。C++ は ctypes を通さない native の計測、Python は ctypes 経由の計測である。キーは対応するが、値を直接比べない。 |
| `seed` | `seed` | なし。 |
| `games` | `games` | なし。 |
| `ticks_per_game` | `ticks_per_game` | なし。 |
| `warmup` | `warmup` | なし。 |
| `repeats` | `repeats` | なし。 |
| `median_startup_ms` | `median_startup_ms` | 単位（ms）と中央値の求め方は同じ。計時の範囲は異なる。C++ は `HeadlessRuntime` の生成、Python は `NativeRuntime` の生成である。Python 側が共有ライブラリの読込みを含むかは未確認。 |
| `median_observations_per_second` | `median_observations_per_second` | 式は同じ（games × ticks を観測時間の中央値で割る）。計時は、C++ が各 player の `observe`、Python が `observe` か `observe_many` の呼び出しである。 |
| `median_tick_advances_per_second` | `median_tick_advances_per_second` | 式は同じ（ticks を tick 時間の中央値で割る）。tick 時間は、提案の提出と `advance` を含む。 |
| `median_decision_roundtrips_per_second` | `median_decision_roundtrips_per_second` | 式は同じ（games × ticks を全体時間の中央値で割る）。全体時間は、観測・判断・提出・進行を含む。 |
| `median_fixed_horizon_episodes_per_second` | `median_fixed_horizon_episodes_per_second` | 式は同じ（games を全体時間の中央値で割る）。 |
| `trace_checksum` | `trace_checksum` | 桁の表記が違う。C++ は `std::hex` で出すため、0 埋めされず 16 桁未満になり得る。Python は `016x` で 16 桁に揃える。同じ値でも文字列は一致しないことがあるため、比べる時は 16 進数として読む。C++ 側を 16 桁に揃えるかは未決定。 |

- Python 版だけの項目: `python_version`、`python_implementation`、`platform`（実行環境）。`serial` と `batched` の 2 つの scope（C++ にはない）。ワーカー数に関する項目（`workers_compared`、`matching_worker_traces`、`speedup` など）は `runtime_bridge_benchmark.py` の別の出力であり、CLI の項目ではない。
- C++ 版だけの項目: なし。CLI の項目はすべて Python 版にキーの対応がある。
- 計測の本体: 本節の計測は `runtime/src/benchmark_runner.cpp`（標準 CPU の対戦の計測）ではなく、`benchmarks_cpp/headless_runtime_benchmark.cpp` が行う。`benchmark_report.cpp` の JSON は標準 CPU の単独形式の出力であり、この CLI の出力には使われない。
- 入力の上限: C++ は範囲外・不正な引数を終了コード 2 で拒否する（テストの `test_invalid_arguments_exit_2`）。Python 版の `parse_args` の上限（games 1〜64、ticks 1〜1000000、warmup 0〜10、repeats 1〜21）も同じ値である。
- 未確認: `runtime_bridge_benchmark.py` の `NativeRuntime` の生成が共有ライブラリを読み込むかは、`src/tetris/learning/native_runtime.py` を読んでいない。そのため `median_startup_ms` の計時範囲の差は確定していない。
