# CPUベンチマーク移植

## 要約

- 目的: 旧 Python の CPU ベンチマーク（`src/tetris/benchmark/`）が何を測り、どの形式で出力するかを整理し、C++ 版で同じ項目を測るための範囲と順序を定める。
- 状態: 提案
- 最終確認日: 2026-12-23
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
- 指定: `--strength`（easy・normal・hard、既定 easy）、`--seed`（既定 1）、`--max-pieces`（既定 100、両者の総ピース数の上限）。`--games` とは同時に使えず、指定すると終了コード 2 になる。
- 出力のキー（この順）: `versus_benchmark_schema_version`（値 1）、`mode`（値 `cpu-versus`）、`level`、`seed`、`max_pieces`、`winner`（勝者のプレイヤー番号 0 または 1。引き分けは `null`）、`total_pieces`（両者の配置数の合計）、`outgoing_attack`（添字がプレイヤー番号の攻撃量の配列）。
- 終了コード: 成功は 0、不正な引数は 2、実行時の例外は 1。
- 検査: [versus_autoplay_cli_test.cpp](../../tests_cpp/versus_autoplay_cli_test.cpp) が、キーの有無、値の範囲、同じ引数での出力の一致、不正な引数の終了コード 2 を確かめる。

## C++ 版で実装する範囲

### 既存の C++ の部品で足りるもの

[CPU移植範囲.md](CPU移植範囲.md) の結論にある、攻撃量の算出（`attack_for_clear`）、T-Spin 判定（`is_t_spin_placement`）、盤面の占有取得、衝突判定、ミノの形状を使う。盤面指標は旧版の定義（[board_metrics.py](../../src/tetris/benchmark/board_metrics.py) L21〜55）に合わせて新規に書く。

### 実装の順序（提案）

1. 盤面指標（`stack_height`、`holes`、`bumpiness`）と、出力の型（schema 4 と schema 1 のキー）を作る。テストは本書の表の盤面指標の行で確認する。
2. 単独ゲームの実行器を作る。戦略（段階5）が必要なので、旧版と同じ操作列になるまでは、結果の一致を確認条件にしない。
3. 重み掃引を作る。単独の実行器と、候補の作り方（倍率と絶対幅）を移す。
4. 比較を作る。単独の実行器を 3 回呼ぶだけである。
5. 対戦を作る。`VersusSession` と同じ進行（garbage の seed、KO の判定）が C++ 側にあるかを先に確認する（[未確認の点](#未確認の点)）。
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

## 未確認の点

- `src/tetris/cpu/` の中身（戦略、探索、準備度、観測の受け渡し）は読んでいない。旧版の既定値はファイル名と定数の検索で確認しただけである。
- `runtime_bridge_benchmark.py` は冒頭と関数の一覧だけを読んだ。本書の対象外とした。
- `tests/test_runtime_bridge_benchmark.py`、`tests/test_standard_cpu.py`、`tests/test_standard_cpu_config.py`、`tests/test_versus_cpu.py` は読んでいない（依頼の対象外）。
- `load_standard_cpu_config` と `standard_cpu.json` のスキーマは読んでいない。テストに出る `"version": 1` と `weights` の 6 項目だけを確認した（[test_cpu_benchmark.py](../../tests/test_cpu_benchmark.py) L124〜136）。
- C++ 側のソースは読んでいない。C++ の状況は [CPU移植範囲.md](CPU移植範囲.md) の記述だけを根拠にした。
- C++ 側に `VersusSession` と同等の対戦進行、KO の判定、garbage の seed の仕組みがあるかは確認していない。
- C++ 側で CLI を持つかどうか、出力の JSON をどう書くかは決めていない。
- 対戦の勝敗は `_winner_player`（[standard_cpu_versus_benchmark.py](../../src/tetris/benchmark/standard_cpu_versus_benchmark.py) L228〜234）の定義だけに基づく。`VersusSession` 側の勝敗定義は読んでいない。

## 変更履歴

- 2026-12-23: 初版。旧版のベンチマークとテストの期待値から作成。
