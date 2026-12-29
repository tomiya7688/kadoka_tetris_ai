# 候補配置の教師regretと複数planner合意度

## 要約

- 目的: 候補配置ごとに「最良候補との差（regret）」と、複数plannerの選択の「合意度」を保存し、教師データの信頼度を判断できるようにする設計を定める。
- 状態: 一部実装（Python の regret・合意度の計算、JSON Lines の書き出し、Dataset Registry への登録。収集の実行と C++ 側は未実装）
- 最終確認日: 2026-12-24
- 親ページ: [設計書の目次](../README.md)
- 関連: Issue #117、[CPU Hold判断](CPU_Hold判断.md)、[モンテカルロ探索](モンテカルロ探索.md)、[CPUベンチマーク移植](CPUベンチマーク移植.md)

この文書は、Issue #117 の設計を整理したものです。既存の到達可能配置の探索（`best_placement_reachable`）を単一の教師として使う現状に対し、候補ごとの差と複数plannerの一致を保存する案を提案します。Python 側の計算と登録は実装済みです（後述の「実装の状態」）。

## 背景と範囲

- 解決する問題: 教師を1つの評価式だけで作ると、その評価式の偏りが教師に黙って入ります。どの局面の教師が信頼できないかも分かりません。
- 対象: 可視の盤面と操作中のミノから得る配置候補の教師データ（オフライン収集）。
- 対象外: 学習モデルの構造、学習の損失関数、リアルタイムのCPU判断の変更、Hold判断（[CPU Hold判断](CPU_Hold判断.md)で扱う）。

## 既存の仕組み（読んだ範囲の要点）

| 対象 | 要点 |
| --- | --- |
| `enumerate_hard_drop_placements`（`placement_search.hpp`） | 操作中のミノを真上から1回ハードドロップした最終位置を列挙する。`PlacementCandidate` は回転と基準座標を持つ。 |
| `best_placement`（`core/src/cpu_search.cpp`） | ハードドロップ候補ごとに盤面のコピーへ固定し、`clear_full_rows` の後に `score_board` で評価する。厳密に高い候補だけで更新するため、同点は列挙順で先の候補が残る。 |
| `enumerate_reachable_placements`（`core/src/reachable_placement.cpp`） | 横移動・回転（キック 0, -1, +1, -2, +2）・下移動をBFSで探索する。最終セル集合が同じ候補は `(x, y, rotation)` が最小のものを1つ残し、`(x, y, rotation)` の昇順で返す。旧Pythonの `_reachable_placements` の規則に合わせている。 |
| `best_placement_reachable`（`core/src/cpu_reachable_search.cpp`） | 上の到達可能候補を同じ評価式で比べ、最良の `ScoredPlacement` を返す。候補が無ければ `std::nullopt`。 |
| Python側のplanner（`src/tetris/cpu/visible_placement_planner.py`、`src/tetris/ai/monte_carlo_planner.py`） | 先読みや探索で配置を選ぶ。C++の評価式とは別実装であり、複数plannerの候補として使える。 |
| テスト（`tests_cpp/reachable_placement_test.cpp`、`tests_cpp/cpu_reachable_search_test.cpp`、`tests/test_reachable_placement_search.py`） | 到達可能候補と最良配置の期待値を確認している。 |

既存の評価の尺度は `score_board` と `BoardWeights` の1種類だけです。生存と攻撃を別の尺度として計算する関数は、現在のソースには見当たりません（未検証）。

## 用語

- 候補集合 C(o): 観測 o から `enumerate_reachable_placements` で得る、重複の無い到達可能配置の集合。
- 尺度 s_k(c): 候補 c を置いて消去した後の盤面を、尺度 k で評価した値。尺度 k は盤面評価（`score_board`）から始める。生存と攻撃は後で定義する。
- regret（最良候補との差）: 観測 o と尺度 k で、`regret_k(c) = max over c' in C(o) of s_k(c') - s_k(c)`。常に0以上で、最良候補の regret は0になる。
- 複数plannerの選択: planner p_i が観測 o から選ぶ候補 c_i。
- 合意度 A(o): 同じ観測を見たn個のplannerの選択が一致する割合。`A(o) = 2 / (n(n-1)) × Σ_{i<j} [c_i = c_j]`。nは2以上とし、n=1では定義しない。A(o) は0以上1以下で、1は全planner一致を表す。

## 比較した案

| 案 | 内容 | 利点 | 欠点 | 判断 |
| --- | --- | --- | --- | --- |
| 案A: 単一教師 | `best_placement_reachable` の選択だけを教師にする。 | 既存APIをそのまま使い、実装が最も小さい。 | 評価式の偏りが教師に入っても検出できない。局面ごとの信頼度が無い。 | 採用しない。ただし比較の基準（ベースライン）として残す。 |
| 案B: 候補の順位だけ | 全候補の順位と regret を教師にし、planner の合意は使わない。 | 1局面から多くの教師を得られる。 | 尺度そのものが誤ると、regret も誤る。どの局面を疑うかの手がかりが無い。候補ごとの保存量が増える。 | 採用しない。 |
| 採用案C: 尺度・順位・合意を保存 | 候補ごとに尺度の値を保存し、各plannerの順位・regret・選択を保存する。合意度 A(o) が1未満の局面を再評価対象にする。 | 評価式の偏りを planner 間の不一致として見つけられる。局面ごとの信頼度が分かる。 | 保存量と計算量が増える（未計測）。planner の選び方に結果が左右される。 | 採用する。 |

採用理由は次の通りです。案Aでは評価式の誤りが検出できません。案Bでは、尺度が誤ったときに regret も誤ったまま使われます。案Cは、尺度の誤りを複数 planner の不一致として捉え、その局面を再評価できます。

## 設計

### 1. 保存する項目

観測ごとに次を1レコードとして保存します。

- 観測: 可視の盤面、操作中のミノ、可視のNEXT。隠れた次のミノ（7-bagの未出現分）は入れない。
- 候補: `PlacementCandidate` の `(x, y, rotation)` と、尺度ごとの値 s_k(c)。
- planner: 名前、設定、選んだ候補、その候補の順位（同点は列挙順）、尺度 k での regret。
- 合意: A(o)、不一致の有無、再評価対象の印。

### 2. 再評価と隠れbagの除外

- A(o) が1未満の観測を再評価対象にする。再評価では、より多くのplannerか、より深い探索を使う。
- 隠れbagの情報は教師の入力から除外する。観測の作成は既存の可視Observationの規則に従う。

### 3. 検証の方法

- 単一教師（案A）と採用案Cを、固定seedのもとで比べる。比べる指標は生存tick、攻撃、遅延とする。
- 性能の改善は実測で判断し、計算量の見積もりだけで採用しない。

## インターフェース

- 呼び出し元: 教師データを作る収集ツール（未作成）。
- 呼び出し先: `enumerate_reachable_placements`、`score_board`（既存）。
- 互換性: 既存の `best_placement` と `best_placement_reachable` の戻り値・同点規則は変えない。収集は新しい関数として追加する。

## 未検証の点

- 生存と攻撃の尺度の定義（現在のソースに無い）。尺度の単位と正規化は未定です。
- 使うplannerの組と数n。合意度の高い・低いの基準値。
- regret の閾値と再評価の打ち切り条件。
- 保存量と計算量の見積もり（未計測）。
- 同点の扱い（列挙順）が合意度と regret に与える影響。
- Issue #117 の参照先（Othello 側の設計）は、この文書では読んでいません。
- 固定seed比較の結果と、既存のAPI・ルールとの互換性は、実装後に記録して確認します。

## 実装の状態

- 実装済み（Python）: `tools/learning/teacher_data.py`。`candidate_regret`（regret と順位）、`planner_agreement`（合意度）、`build_record`（1観測のレコード）、`export_records`（JSON Lines の入出力）、`register_teacher_dataset`（manifest の作成と Registry への登録）。
- 入力: 1行1観測の JSON。`observation_id`・`candidates`（`x`・`y`・`rotation` の整数）・`scores`（候補と同じ件数の有限の数）を必須とし、任意で `planners`（planner 名から評価値一覧への dict）を持つ。`expected` は検証用の項目で、読み飛ばす。
- 出力: 1行1観測の JSON Lines。`candidate_count`・`best_index`・`agreement`（planner が2件未満なら null）・`planner_choices`・候補ごとの `score`・`regret`・`rank`。
- regret と順位は `placement_regret.hpp` の定義（同点は列挙順、順位は1始まり）と一致させる。一致は fixture `tests_cpp/data/candidate_regret_fixture.jsonl` の期待値で確かめる。
- テスト: `tests/test_learning_teacher_data.py`（12件）。
- 未実装: 観測からの候補収集（C++ の `enumerate_reachable_placements` とPythonのplannerを呼ぶ収集ツール）、尺度 s_k の定義、再評価の打ち切り条件。C++ 側の実装とテストは無い。
- 登録の形: 基準ディレクトリに `regret_records.jsonl` と `manifest.json` を置き、Registry は `tools/learning/dataset_registry.py` の `register_dataset` を使う。manifest には浮動小数点を入れない。

## 関連資料

- Issue #117（候補配置の教師regretと複数planner合意度、優先度P2）
- 実装の場所（既存）: `core/src/cpu_search.cpp`、`core/src/cpu_reachable_search.cpp`、`core/src/reachable_placement.cpp`
- テスト（既存）: `tests_cpp/reachable_placement_test.cpp`、`tests_cpp/cpu_reachable_search_test.cpp`、`tests/test_reachable_placement_search.py`
