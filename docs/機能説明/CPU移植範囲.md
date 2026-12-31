# CPU 移植範囲

## 要約

- 目的: 旧 Python の CPU（`src/tetris/cpu/`）を C++ に移すとき、どこまでが既存 C++ で代替でき、どこから新規実装が必要かを定める。
- 状態: 提案
- 最終確認日: 2026-12-28
- 親ページ: [../README.md](../README.md)
- 関連: [配布入口の切替計画.md](配布入口の切替計画.md)、[../cpp-core-migration.md](../cpp-core-migration.md)

## 結論

- 既存の C++ で代替できるのは、攻撃量の算出（`attack_for_clear`）、T-spin 判定（`is_t_spin_placement`）、盤面の占有取得、衝突判定、ミノの形状だけです。
- 配置探索、盤面評価、準備度（T-spin・パーフェクトクリア）、攻守の切替、戦略と操作列の管理は、C++ に無く新規に書く必要があります。
- 旧 CPU は乱数を使いません。C++ 版も乱数に依存させず、同じ盤面で同じ手を選ぶことを確認条件にします。

## 機能ごとの対応

| 旧 Python | 役割 | C++ での扱い |
|-----------|------|--------------|
| `standard_cpu_strategy.py` | 行動の決定、操作列の管理、冷却 | 新規。C++ に同等なし |
| `standard_cpu_config.py`、`standard_cpu_profile.py` | 重みと強さの設定 | 新規。JSON 読込は依存の判断待ち |
| `visible_placement_planner.py` | 到達可能な配置の BFS、落下、行消去 | 新規。`can_place` と `ActivePiece::cells()` は流用可 |
| `visible_board_evaluator.py` | 盤面の評価（列高・穴・被覆・凹凸・消去） | 新規。既定の重みは旧版の値 6 個を使う |
| `visible_attack_placement_planner.py` | 攻撃量を加点したプランナー | 攻撃量は `attack_for_clear` で代替。探索と評価は新規 |
| `visible_t_spin_readiness.py`、`visible_t_spin_ready_planner.py` | T-spin の準備度 | 判定は `is_t_spin_placement` を流用。候補の全数探索は新規 |
| `visible_perfect_clear_readiness.py`、`visible_perfect_clear_ready_planner.py` | パーフェクトクリアの準備度 | 新規。盤面の可視セルの扱いに注意が必要 |
| `versus_standard_cpu_strategy.py` | 攻守の切替（閾値 4 つ） | 新規。`VersusSession` の結果を入力に使う |
| `visible_cpu_controller.py`、`visible_versus_cpu_controller.py` | 観測を戦略に渡し、操作を返す | 新規。`observe_player` を入口に使える |

## 移植の注意点

- 盤面の y 座標の原点（上端が 0 か）と、可視行と隠し行の範囲を、旧版と C++ 版で揃える必要があります。
  - 確認済み: C++ の `Board` は隠し行を含む上端を 0 とし、旧 Python は可視領域の上端を 0 とします。純関数の `placement_rules` は C++ の座標で作り、旧版との差は隠し行数の分のオフセットとして扱います。
  - 天井より上（y<0）のセルは、C++ では衝突扱いです。旧 Python の `_can_place` は許容していたため、差があります。
- `GameState::is_t_spin` は現在の盤面に束縛された判定です。旧版は配置ごとに占有を問い合わせるため、そのまま使えません。
- `Board::clear_full_rows` は盤面を変更します。探索では、消去後の状態を返す純関数の版が必要です。
- 旧版の `_rotate_state` は回転とキック（dx の順 0, -1, 1, -2, 2）を使います。C++ 版のキック表が同じかを、先に確認する必要があります。

## 段階的な移植（提案）

1. 盤面評価（`visible_board_evaluator` 相当）を C++ に移し、旧版と同じ盤面で同じ点数になることをテストで確かめる。
2. 純関数の衝突判定と行消去、回転とキックの表を用意する。
3. 配置探索（BFS とドロップ列挙）を移し、旧版と同じ候補集合になることを確かめる。
4. 攻撃プランナーと準備度を移す。
5. 戦略（攻守の切替、操作列、冷却）を移し、旧版と同じ操作列になることを確かめる。

## 実装の状況

- 段階1（盤面評価）: `BoardEvaluator` は実装済みです。占有セルの変換（`occupied_cells_for_evaluator`）と、盤面から評価点を得る `score_board` も追加しました。標準 CPU の重みは `standard_cpu.json` から `weights_from_cpu_config` で写せます。
- 段階2（配置探索）: ハードドロップで到達する配置候補の列挙（`enumerate_hard_drop_placements`）と、配置後に消える行数（`lines_cleared_if_placed`）を追加しました。横移動の途中経路は見ていません。
- 段階3 の追加（2026-12-23）: 到達可能配置（横移動・回転キック）の列挙、T-Spin 準備度（`best_attack`）、パーフェクトクリア準備度（盤面判定）、CPU 制御の入口 `decide_cpu`（攻守切替・探索プロファイル・先読みを 1 回の決定にまとめる）を純関数で追加しました。
- 段階4 の追加（2026-12-23）: コンボ・B2B・T-Spin を考慮する攻撃量 `resolve_attack_context` を追加しました。mini は normal と同じ攻撃表です。
- 配置から操作列を作る `placement_to_actions` を追加しました（回転は時計回りのみ、キックの途中経路は扱いません）。
- 段階3（配置評価の最良手）: 配置候補ごとに消去後の盤面を `score_board` で評価し、最良の配置を選ぶ `best_placement` を追加しました。同点は列挙順の先頭を選び、置けない盤面は空を返します。攻守の切替（モード判定と重み倍率）は純関数 `select_versus_mode`・`mode_weights`・`scale_board_weights` として実装しました。探索の深さ（easy 1 手・normal 2 手・hard 3 手、行動間隔と先読みの割引）は `search_profile_for` として純関数で実装しました。先読み（2 手）の配置探索 `best_placement_lookahead` を追加しました。旧版との差は次のとおりです。（1）根の候補はハードドロップで到達する配置だけです。旧版の横移動・回転キックで到達する配置は未対応です。（2）次のミノを置けない盤面では、旧版に合わせて -1000000 を加点します。（3）ホールドは未対応です。準備度と、探索の深さを使う CPU の制御への接続は未実装です。
- 段階4（攻撃量）: 配置候補ごとの消去行数と攻撃量を返す `attack_placements` を追加しました。T-Spin・コンボ・B2B・パーフェクトクリアは未対応で、false・0 として扱います。
- 段階5 以降（準備度、戦略）は未実装です。

## 重力（落下間隔・ロック遅延のリセット上限）

- 旧版・C++ の既定値: 落下間隔 30 tick、ロック遅延 30 tick、リセット上限 15 回です。出典は未検証の仮定です（`core/include/kadoka/tetris/gravity_policy.hpp` の既定引数。`app/sdl/main_sdl.cpp` は間隔 30・遅延 30 を指定）。
- TETR.IO の値: 未確認（調べた資料と結果）です。落下間隔とリセット上限の値は見つかりませんでした。
  - tetris.wiki「TETR.IO」（https://tetris.wiki/TETR.IO 、2026-12-28 取得）: 重力は G（秒/行）で書かれています。「Gravity starts at 20G. Lock delay starts at 24F」は QUICK PLAY の特定モードの開始値で、既定値ではありません。
  - tetris.wiki「Lock delay」（https://tetris.wiki/Lock_delay 、2026-12-31 取得）: 一般論です。ガイドライン系の多くは move reset を使うとあり、TGM2 の T.A. Death は 15 フレームのロック遅延と記載されています。TETR.IO の値の記載はありません。
  - tetris.wiki「Move reset」（https://tetris.wiki/Move_reset 、2026-12-31 取得。本文は Infinity の記事へのリダイレクトで、move reset は Easy Spin とも呼ばれるとあります）: 「2007 年以降のほとんどのゲームは、ピースが固定されるまでの move reset が 15 回」とあります。出典は一般論で、TETR.IO の記載ではありません。
  - tetris.wiki「Gravity」（https://tetris.wiki/Gravity 、2026-12-31 取得）: フレーム単位の落下間隔（例: 30 tick）の記載は見つかりませんでした。
  - tetr.io/about/guide/ は 404 でした。GitHub のコード検索（`lockResets`）は TETR.IO の互換実装を示さず、採用していません。
- 照合: 旧版・C++ の既定値（30・30・15）と TETR.IO の値は、TETR.IO 側が未確認のため判定できません。
- 確信度: 値は未確認のため、確信度を付けられません。

## 未確認の点

- C++ 側のキック表の内容と `Board::clear_full_rows` の本体。
- 旧版の既存テスト（`tests/`）の内容。移植後に、同じ期待値で再利用できるかを確認する必要があります。
- 旧版の観測の入力（`PlayerObservation`）と、C++ の `observe_player` の項目が一致するか。

## 変更履歴

- 2026-12-20: 初版。調査結果から作成。
- 2026-12-20: 段階3（最良手）と段階4（攻撃量）の実装状況を追記。
- 2026-12-20: 攻守切替（段階3）の純関数を追記。
- 2026-12-20: 探索プロファイル（段階3）の純関数を追記。
- 2026-12-23: 先読み（2 手）の配置探索を追記。旧版との差を明記。
- 2026-12-23: CPU の 1 手先読み（depth=1）と先読みの根（depth≥2）を、到達可能配置の列挙に切り替えた。旧版との差は、根の候補が横移動・回転キックを含む点だけになった。
- 2026-12-23: 先読みの次のミノの候補も到達可能配置にした。先読みの候補集合は旧版と一致する（旧版の探索に一致させた。ただし、旧版との差の確認は未実施）。
- 2026-12-23: ベンチマークの 1 ゲーム実行（`run_benchmark_game`）を追加した。攻守の状況は自分の列高だけを使い、妨害と相手は 0 とする。Hold は未対応。
- 2026-12-23: ベンチマークの CLI（`kadoka_tetris_benchmark_cli`）を追加した。JSON の summary と games には、未計測の項目も 0 として出力される（runtime 側の出力を変えるまでの暫定）。
- 2026-12-23: 到達可能配置の照合（`reachable_golden_test`）を追加した。旧版の最終セル集合（生の候補を重複除去したもの）と、C++ の列挙のセル集合が 7 種 × 40 盤面で完全に一致する（不一致 0）。旧版は最終セルが可視の範囲（y≥0）の候補だけを返すため、隠し行へはみ出す候補は比較対象外。
- 2026-12-28: 重力（落下間隔・リセット上限）の節を新設。TETR.IO の値は未確認と記録。
