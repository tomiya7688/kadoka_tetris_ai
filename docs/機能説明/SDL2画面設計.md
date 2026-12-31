# SDL2画面設計

## 要約

- 目的: SDL2 で作り直すゲーム画面について、旧 pygame 画面（`src/tetris/adapters/pygame_app.py`、`pygame_versus_app.py` と、描画を担当する `pygame_view.py`、`pygame_versus_view.py`）の画面構成、描画の要素、入力の経路を整理する。移植計画の材料にする。
- 状態: 提案
- 最終確認日: 2026-12-29
- 親ページ: [../README.md](../README.md)
- 関連: [../decisions/0002-cpp-game-python-tooling-sdl2-gui.md](../decisions/0002-cpp-game-python-tooling-sdl2-gui.md)（GUI は SDL2 で C++ 実装する）、[../cpp-core-migration.md](../cpp-core-migration.md)、[対戦UIと可視Observation.md](../対戦UIと可視Observation.md)、[配布入口の切替計画.md](配布入口の切替計画.md)
- 範囲: 画面の構成、描画の要素、キー入力から操作までの経路。対象外: 盤面ルール、CPU の評価、JSONL API の仕様、ベンチマーク（画面を持たない）。
- 用語: 旧版の入力は `InputAction`（`application/input_action.py`）と `KeyboardBindings`（`adapters/keyboard_bindings.py`）で扱います。依頼文にある `SemanticAction` という名前は、現行コードには無く、同じ役割は `InputAction.action`（文字列）と `SEMANTIC_ACTIONS` が担っています。
- 根拠: 本ページの記述は、旧 Python 版のソースを読んで確認した内容です。確認していない挙動は「推測」と明記します。

## 画面一覧

旧版には、次の4つの出力モードがあります（`src/tetris/main.py` の分岐に基づく）。

| 画面（旧版の名前） | 起動条件 | 役割 | 遷移 |
|--------------------|----------|------|------|
| 1人用画面（`PygameApp`） | 既定。`--versus` が無く、ベンチマーク・スモークテストでない場合 | 1人のプレイヤーが盤面を操作する。`--cpu-level` を指定すると、CPU が同じ盤面を操作し、キーボード入力は無視される | 起動 → 操作中 → 終了（ウィンドウを閉じると `running` が偽になり、`run` が 0 を返して終了） |
| 対戦画面（`PygameVersusApp`） | `--versus` | 2つの盤面を左右に並べ、プレイヤー 0 と 1 がそれぞれのキーで操作する。`--versus-cpu-level` を指定すると、プレイヤー 1 は CPU になる | 起動 → 対戦中 → 終了（ウィンドウを閉じると終了）。片方が KO になっても画面は閉じず、KO の表示だけが出る |
| スモークテスト | `--smoke-test` | 画面を開かない。`--api-port` を指定した場合だけ JSONL API の待ち受けを開始して閉じ、終了コード 0 を返す | 起動 → 終了（画面なし） |
| ベンチマーク | `--benchmark-cpu`、`--benchmark-weight-sweep`、`--benchmark-versus` | 画面を開かず、計測結果を出力する | 対象外（SDL2 画面の対象に含めない） |

### 1人用画面の補足

- 再開、ポーズ、リスタートの操作は無いと確認しました。
- `GameState.game_over` は立ちますが、1人用画面では描画されず、ゲームオーバーの専用画面も無いと確認しました（推測ではなく、描画コードに該当部分が無いことによる）。
- ウィンドウの見出しは `Kadoka Tetris` です。

### 対戦画面の補足

- ウィンドウの見出しは `Kadoka Tetris - Versus` です。
- 対戦の処理（攻撃、おじゃま、KO 判定）は `VersusSession` が担い、画面はその結果を表示します。
- 1人用画面と違い、KO は画面に `KO` として表示されます。

## 描画の要素一覧

旧版の描画は、`PygameView.draw_state`（1人用）と `PygameVersusView.draw_states`（対戦）で行います。どちらも、毎フレーム画面を塗りつぶし直してから描きます。

### 1人用画面

| 要素 | 描いていた内容 | 色・配置（旧版の値） | 元になる状態 |
|------|----------------|----------------------|--------------|
| 背景 | 画面全体を暗い色で塗る | RGB (15, 15, 20) | なし |
| 盤面領域 | 盤面の可視部分の背景 | RGB (35, 35, 45)、左右の側パネルの間 | `Board` の幅と可視高さ |
| 固定ブロック | 盤面に固定されたセル | RGB (80, 190, 220)。隠し行（`hidden_rows`）は描かない | `Board.cells()` |
| 操作中のミノ | 現在操作中のミノの 4 セル | RGB (220, 190, 80) | `GameState.active` |
| ACTIVE | 操作中のミノ名のラベルと値。無い時は `-` | 左パネル上部 | `active.kind.value` |
| HOLD | ホールドしているミノ名。無い時は `-` | 左パネル下部 | `GameState.hold` |
| NEXT | 次に出るミノ名を縦に並べる | 右パネル。1件ごとに 30px ずつ下へ | `GameState.next_pieces` |

- セルは正方形で、1 セルの大きさは既定 24px、側パネルは 6 セル分です。
- 文字は pygame の既定フォントを、セルの大きさに応じた大きさで描いていました。
- 文字色は RGB (225, 225, 235) です。

### 対戦画面

| 要素 | 描いていた内容 | 色・配置（旧版の値） | 元になる状態 |
|------|----------------|----------------------|--------------|
| 背景 | 画面全体を塗る | RGB (15, 15, 20) | なし |
| プレイヤー名 | `P1`、`P2` のラベル | 各盤面の左上 | プレイヤー番号 |
| 盤面領域と固定ブロック | 1人用と同じ | 1 セルは既定 20px | `Board` |
| 操作中のミノ | 1人用と同じ | RGB (220, 190, 80) | `GameState.active` |
| ACTIVE、HOLD | 1人用と同じ（ラベルと値） | 左側パネル | `active`、`hold` |
| NEXT | 次のミノ名 | 右側パネル、1件ごとに 24px | `next_pieces` |
| GARBAGE | おじゃま予定の行数（受け取る予定の攻撃量） | 右側パネル、NEXT の下 | `VersusSession.results[p].incoming_garbage` |
| KO | ゲームオーバーの表示。`game_over` のときだけ | 右側パネル、GARBAGE の下 | `GameState.game_over` |

- 2つの盤面の間は 2 セル分の隙間です。
- 盤面は 2 つとも同じ大きさで、プレイヤー番号の小さい方を左に描きます。

## 入力の流れ

### 経路

旧版の入力は、次の順に流れます（`PygameApp.run` と `PygameVersusApp.run` の 1 フレームの処理に基づく）。

1. **キーイベント取得**: pygame の `KEYDOWN` を読む。`QUIT` は実行を止める合図になる。`KEYDOWN` 以外は捨てる。
2. **キー名の変換**: `pygame.key.name(event.key)` で、キーの名前（例: `left`、`space`、`z`）を得る。
3. **割り当ての照会**: `KeyboardBindings.action_for_key(player, key_name)` で、プレイヤーごとの割り当てから操作名を得る。キー名は前後の空白を除き、小文字に直してから照会する。割り当てが無いキーは無視する。
4. **入力の作成**: `InputAction(player, action)` を作る。`action` は `SEMANTIC_ACTIONS` に含まれる必要があり、外れた値は `ValueError` になる。
5. **ルーターへの投入**: `InputRouter.submit` が、プレイヤーごとの連番（`sequence`）を付け、現在の `tick` を付けて `Command` にする。
6. **エンジンへの登録**: `TickEngine.submit` が、過去の tick、同じ `(player, tick, sequence)` の重複を拒否し、その tick の保留リストへ入れる。
7. **1 tick の実行**: `TickEngine.advance` が、その tick の命令を `(player, sequence)` の順に並べ、対応する `GameState` の操作を呼ぶ。その後、tick を 1 進める。
8. **描画**: `view.draw_state`（対戦は `draw_states`）で画面を描き直す。
9. **待機**: `clock.tick(fps)` で、既定 60 fps に合わせる。

### 入力の発生源

1 フレームで、次の 3 つの発生源を順に投入します。

| 発生源 | 旧版の扱い |
|--------|------------|
| キーボード | 1人用は、CPU が無いときだけ受け付ける（`accept_actions`）。対戦は、CPU が担当するプレイヤーのキーを無視する |
| JSONL API | `api_port` を指定したときだけ、`drain()` の結果を投入する。対戦画面では API を使わない（`--versus` と `--api-port` は併用できない） |
| 内蔵 CPU | `cpu_strategy` があるとき、`choose_action` の結果を投入する。CPU が無い場合は何もしない |

### 操作と割り当て

| 操作名（`SEMANTIC_ACTIONS`） | 既定のキー（プレイヤー 0） | 既定のキー（プレイヤー 1） | `TickEngine.advance` の処理 |
|------------------------------|----------------------------|----------------------------|-----------------------------|
| `move_left` | `left` | `a` | `game.move(-1)` |
| `move_right` | `right` | `d` | `game.move(1)` |
| `rotate_cw` | `up` | `w` | `game.rotate(1)` |
| `rotate_ccw` | `z` | `q` | `game.rotate(-1)` |
| `soft_drop` | `down` | `s` | `game.move(0, 1)` |
| `hard_drop` | `space` | `f` | `game.hard_drop()` |
| `hold` | `c` | `e` | `game.hold_piece()` |

- 割り当ての設定ファイルは `input.json` で、`load_keyboard_bindings` が `UserData/Config` から読みます（無ければ既定値で作ります）。
- 読み込み時に、7 つの操作がすべてそろっているか、未知の操作が無いか、同じキーを 2 回使っていないか、プレイヤー間で同じキーを共有していないかを検証します。
- 1人用の画面は、`--player` で選んだプレイヤーの割り当てだけを使います。

## 実装の状況

- 最小ウィンドウ `app/sdl/main_sdl.cpp` を作成しました。CMake では SDL2 が見つかったときだけ `kadoka_tetris_sdl_app` をビルドし、ダミードライバで 3 フレーム描画するスモーク試験を ctest に登録しています。
- 盤面の占有セルを灰色の矩形で描画します。セルの座標計算は SDL に依存しない `app/view/board_layout`（テスト付き）が行います。
- 操作中のピースを青、次のピースを右側のプレビュー欄に黄色で描画します。ピースの座標計算も `board_layout`（テスト付き）が行い、隠し行のセルは描きません。
- キー入力は既定の割当（player 0）で操作名に変換し、HeadlessRuntime へ送ります。盤面の変更はこの経路だけで行います。重力は有効です（落下間隔とロック待ちは各30 tick）。
- 残ライン数を、盤面の右側に小さな正方形の列（10個ずつ折り返し）で描きます。座標は `board_layout` の `lines_bar_rects`（テスト付き）が計算します。
- 単独モードの得点を、残ライン数の欄の上に白の7セグメント風の数字で描きます。欄の外枠は `score_field_rect`、各桁の矩形は `score_digit_rects`（`app/view/hud_layout.cpp`）が求めます。数字の大きさは1桁 10px、表示は 7 桁を上限に丸めます。
- 得点は `solo_score_for_clear`（`core/include/kadoka/tetris/solo_score.hpp`）で求めます。`app/sdl/main_sdl.cpp` の `solo_score_for_lock` が `GameState::last_lock_event` の値（消去数、T-Spin、B2B、コンボ、全消し）を渡し、ロックごとに積算します。合計は 64bit で保持します。
- 得点の残りの制限は次のとおりです。
  - mini は区別しません。`LockEvent` に T-Spin Mini の区別が無いため、T-Spin Mini も通常の T-Spin の得点で数えます。
  - 1回の `advance` で複数回ロックしたときは、最後のロック1件だけを数えます。
  - 残ライン数の欄は、レベルの欄の下へずらしました（欄の高さと1セル分の間隔）。得点・レベル・残ライン数の欄は上から順に並びます。
- 対戦の相手盤面の位置計算を `app/view/opponent_layout`（テスト付き）に作りました。ウィンドウの右上に、縮小率（整数の比 `shrink_num / shrink_den`、1以下）で縮めた盤面の外枠を求め、可視行の占有セルを矩形へ写します。隠し行は高さに含めません。1セルが1ピクセル未満になる狭いウィンドウでは描画対象を空にします。`app/sdl/main_sdl.cpp` の `--versus` から呼びます（下の「対戦表示の接続」）。
- 対戦表示の接続（`--versus`）を実装しました。両プレイヤーを CPU が動かし、左に自分の盤面（player 0）、右上に縮小した相手の固定セル（player 1）を描きます。
  - 起動: `--versus` で対戦表示になります。`--seed N` で seed を指定し、既定値は 1 です。`--seed` は値を取り、負号や数字以外を含む値は終了コード 2 で拒否します。単独表示では `--seed` は使いません。`--max-pieces N` で各プレイヤーの配置上限を指定でき、既定は 100（`view::kVersusMaxPieces`）です。`N` は 1 以上の整数のみ有効で、0・負数・不正な値は終了コード 2 で拒否します。
  - 盤面: `VersusSession(GameState(seed), GameState(seed + 1000), seed)` を1個だけ持ちます。CPU の判断は `cpu_versus_actions`（`app/view/cpu_autoplay`、相手の列高とおじゃま量を使う。強さは easy）が行い、操作は `apply_cpu_action` で1フレームに1件ずつ適用します。1フレームの最後に `VersusSession::advance` を1回呼びます。
  - 描画: 相手盤面は `versus_opponent_cell_rects`（`app/view/opponent_layout`、テスト付き）で求め、縮小率は 3/4 です（640x480 では1セル12ピクセル、x=520、y=0）。自分の盤面は単独表示と同じ1セル20ピクセルで、中央に置きます。
  - 対戦表示では HeadlessRuntime を使わず、得点・レベル・残ライン数の欄は出しません。P キーの一時停止は従来どおり効きます。キー入力は P 以外を無視します。
  - 制限: 置ける配置が無い CPU は操作を止めるだけで、敗北としては扱いません（`VersusSession` に敗北を入れる API が無いため）。敗北の扱いは後続の作業で決めます。
  - 勝者の表示: `VersusSession::winner()` が勝者を返した最初のフレームで、ウィンドウのタイトルを「kadoka tetris ai - P0 WIN」または「kadoka tetris ai - P1 WIN」に1回だけ変えます。文字列は `versus_winner_label`（`app/view/hud_layout`、テスト付き）が作ります。勝者なしのときは勝者の文字を出しません。引き分け（`VersusSession::outcome` が draw を返し、同時敗北ではないとき、つまり両者が配置上限に達したとき）は、同じ描き方で「DRAW」を出します。文字列は `versus_draw_label`（`app/view/hud_layout`、テスト付き）が作ります。同時敗北と未決定は何も出しません。配置上限は `view::kVersusMaxPieces`（100）で、両者がこの数に達して決着しなければ DRAW を出します（根拠: ベンチ CLI の `--max-pieces` の既定 100 と揃えるため）。時間切れ（tick 上限）はセッションが判定しないため、未対応です。決まった勝者は保持し、後から `winner()` が空に戻っても表示を消しません。画面内には、盤面の中央へ黄色の5x7ビットマップ文字（`app/view/bitmap_font.hpp` の字形、`bitmap_text_rects` で矩形化、1画素4ピクセル、黒い帯の上）で同じ文字列を描きます。SDL_ttf は使いません。字形は大文字英字・数字・空白と一部の記号だけで、未定義の文字は空白の幅で消灯として描きます。
- ゲームオーバー時は盤面の縦中央に赤い帯を描きます。文字の描画は未実装のため、帯で代替しています。
- P キーで一時停止と再開を切り替えます。停止中は advance を呼ばず、操作キーも受け付けません。停止中の表示は未実装です。
- 起動時に設定ディレクトリの `input.json` を読み、player 0 のキー割当に反映します。読み込みは `runtime/src/input_file_loader.cpp` にあり、無ければ既定の割当、不正なら理由を1行出して既定の割当で続行します。P キーは一時停止に固定で、`input.json` で割り当てても一時停止が優先されます。
- 得点の表示は上の欄で実装済みです。レベルの表示も実装済みです。`app/sdl/main_sdl.cpp` が累計の消去行数（ロックごとに `LockEvent::lines` を積算）から `solo_level_for_lines`（`core/include/kadoka/tetris/solo_level.hpp`）でレベルを求め、得点の欄の下に同じ数字描画で描きます。欄の寸法は `level_field_rect`（テスト付き）が求め、表示は3桁を上限に丸めます。レベルの式（1 + 消去行数 / 10）は未検証の暫定式です。表示用の盤面はガベージ行を3段積んだ固定の状態です。

## 人間対 CPU

### 要約

- 目的: SDL2 版で、人間（player 0）が操作し、CPU（player 1）と対戦する表示の入力を決める。実機で確かめる手順は [人間対CPU確認手順.md](人間対CPU確認手順.md) にまとめる。
- 状態: 実装済み（`--versus-human`）。決定事項 1〜6 のとおり。CPU の強さは easy に固定し、`--versus-cpu-level` は未実装。
- 結論: 人間は player 0 の割り当て（既定は矢印・`z`・`space`・`c`、`input.json` があればその値）で操作し、盤面の配置は `--versus` と同じにする。操作は `rt::SemanticAction` で表し、`VersusSession` に直接適用する（`HeadlessRuntime` は使わない）。CLI は `--versus-human` を新設する。
- 根拠: 旧 Python 版の `--versus` と `--versus-cpu-level` は、player 0 を人間、player 1 を CPU にする組み合わせを既に持っています（`src/tetris/main.py` の `_run_versus`。`PygameVersusApp` は `cpu_strategy` を `VisibleVersusCpuController(1, ...)` に渡す）。この規則に合わせると、利用者が旧版と同じ手で遊べます。

### 案の比較

| 案 | 内容 | 利点 | 欠点 | 採否 |
|----|------|------|------|------|
| A | player 0 の割り当てを人間に使い、CPU を player 1 にする。盤面は `--versus` と同じ配置にする | 旧版の `--versus --versus-cpu-level` と同じ割り当て。単独表示と同じキーで遊べる。既存の `action_for_config_key` と `load_player0_key_config` をそのまま使える | 特になし（盤面の描画は `--versus` と共通） | 採用 |
| B | player 1 の割り当て（`a`・`d`・`w`・`q`・`s`・`f`・`e`）を人間に使い、CPU を player 0 にする | 左右の割り当てを入れ替えられる | CPU が左（自分側）に来て、`--versus` の「自分は左」の規則に反する。既定のキー配置を人間が使う理由が無い | 不採用 |
| C | 両プレイヤーに人間のキーを与える（2人で同時に操作） | 同じ画面で 2 人が遊べる | 人間対 CPU の要求から外れる。キーの衝突を調整する作業が増える | 不採用（対象外） |

### 決定

1. 操作の割り当て: 人間の操作は player 0 の割り当てを使う。読み込みは単独表示と同じ規則にする。`input.json` が使えれば `load_player0_key_config` の結果を `action_for_config_key` で引き、使えなければ `action_for_key(0, キー名)` の既定値を使う。
   - 理由: 単独表示の `main_sdl.cpp` の経路（`player0_keys` の有無で分岐する部分）をそのまま使える。旧版の `--versus-cpu-level` と同じ割り当てになる。
   - 補足: `P` は一時停止の切り替えに使い、割り当てには含めない（単独表示と同じ）。
2. 盤面の配置: 人間（player 0）の盤面を左に、単独表示と同じ 1 セル 20px で置く。相手（CPU、player 1）は右上に、`--versus` と同じ縮小率 3/4（640x480 では 1 セル 12px、x=520、y=0）で描く。
   - 理由: 決定事項 8 と同じ配置にすると、描画の経路（`draw_versus_frame`、`versus_opponent_cell_rects`）を変えずに済む。
   - 補足: 自分の盤面が「左」、相手が「右上」という規則は `--versus` の決定事項 1 と 8 に従う。
3. 操作の表現と適用: 人間の操作は `runtime::SemanticAction`（`runtime/include/kadoka/tetris/runtime/headless_runtime.hpp` の `enum class`、7 種）で表す。キー名から操作への変換は `action_for_config_key` または `action_for_key` を使う。適用は、CPU の操作と同じく `GameState` へ 1 件ずつ行う（`apply_cpu_action` の流用を第一候補とする）。`HeadlessRuntime` は使わない。
   - 理由: `HeadlessRuntime` は 1 人用の tick と重力を持つため、`VersusSession::advance` と二重になる。決定事項「対戦表示では HeadlessRuntime を使わない」と同じ理由である。
   - 補足: キーリピートは受け付けない（`event.key.repeat == 0` の `KEYDOWN` だけを使う。単独表示と同じ）。
4. 1 フレームの順序: (a) そのフレームに届いたキーを、届いた順に人間の盤面（player 0）へ適用する。(b) CPU の操作を player 1 にだけ適用する（`cpu_versus_actions` の結果のうち player 1 の分。`advance_versus_frame` の player 0 の CPU 処理は、この表示では行わない）。(c) `VersusSession::advance` を 1 回呼ぶ。(d) 描画する。
   - 理由: 決定事項 5 と 10 の順序（操作を適用してから `advance` を 1 回呼ぶ）を保つ。
5. 人間の KO: `game_over()` が真になった後は、player 0 の操作を無視する。KO の表示は既存の赤い帯と `KO` の描画を使う。
   - 理由: 終了後に盤面を変えない。勝敗の判定は別の作業で決める（決定事項の制限と同じく、`VersusSession` に敗北の API が無い）。
6. CLI: `--versus-human` を新設する。値は取らず、指定されると人間対 CPU の表示にする。
   - 名前の理由: 既存の `--versus` は CPU 対 CPU（決定事項 9）のため、意味を変えない。旧 Python の `--versus-cpu-level` と `--versus-garbage-seed` と同じ `--versus-` の接頭辞を使い、既存名と完全一致しない。`--human` だけでは、対戦か単独かが分からないため採らない。
   - 併用: `--versus` と `--versus-human` を同時に指定したら、終了コード 2 で拒否する（`--seed` の拒否と同じ規則）。`--cpu` と同時に指定した場合も拒否する（player 0 が二重に操作されるため）。
   - seed: `--seed N` を使える。既定は 1 で、盤面は `GameState(seed)` と `GameState(seed + 1000)` にする（決定事項 2 と同じ）。
   - CPU の強さ: 既定の easy に固定する。`--versus-cpu-level` は SDL 版では初版では作らない。

### 実装の状況

- 実装: `app/view/cpu_autoplay.cpp` の `advance_human_versus_frame` が 1 フレームの処理を行う（人間の操作を player 0 へ届いた順に適用し、player 1 の CPU 操作を 1 件適用してから `VersusSession::advance` を 1 回呼ぶ）。`app/sdl/main_sdl.cpp` の `--versus-human` が呼ぶ。
- 実装: `--versus-human` は `--versus` または `--cpu` と同時に指定すると終了コード 2 で拒否する。`--seed N` は `--versus` と同じく使える。
- テスト: `tests_cpp/cpu_autoplay_test.cpp` で、人間の操作の反映、CPU 操作の従来どおりの進行、敗北後の停止（player 0 と player 1）、壁の移動と Hold の無視を確認する。`tests_cpp/human_versus_integration_test.cpp`（`kadoka_tetris_human_versus_integration_tests`）で、同じ人間の操作列とシードの 2 回の実行が一致すること、人間の左右移動と HardDrop が player 0 の盤面に反映されること、人間が何も操作しない時に CPU（player 1）が操作列を 1 件ずつ進めて 1 手置くことを、ヘッドレスで確認する（SDL の窓は使わない）。
- 未確認: 実際のキー入力による手動の操作感（SDL の窓での確認は行っていない。`--frames` のスモークのみ）。

### 未確認

- 未確認: `apply_cpu_action`（`app/view/cpu_autoplay.hpp`）を人間の操作にも流用してよいか。名前が CPU 用のため、実装時に共通の名前へ改めるかは決めていない。
- 未確認: 旧 Python 版で、`--versus-cpu-level` のときに KO 後の入力と勝敗がどう扱われるか（この節では旧版の該当コードを読んでいない）。
- 未確認: `--versus` と `--versus-human` の意味を、将来 Python 版と同じ（`--versus` の既定を人間対人間にする）にそろえるかどうか。
- 未確認: `--versus-human` の表示で、CPU の強さを選ぶ手段（`--versus-cpu-level` 相当）を後で作るかどうか。

## 決定事項

SDL の対戦表示で、相手盤面の入力元を次のとおり決める。根拠は C++ の既存 API（`core/include/kadoka/tetris/versus_session.hpp`、`board_occupancy.hpp`、`app/view/opponent_layout.hpp`、`runtime/src/versus_autoplay.cpp`）である。

1. 保持: 対戦の盤面は `kadoka::tetris::VersusSession` の1個だけが持つ。自分の番号を `me`、相手を `1 - me` とする。
   - 理由: 攻撃とおじゃまの処理は `VersusSession` が行うため、画面が別に盤面を持つと二重管理になる。
2. 構築: `VersusSession(GameState(seed), GameState(seed + 1000), seed)` とする。ベンチ CLI の `--versus` と同じ規則である（[CPUベンチマーク移植.md](CPUベンチマーク移植.md) の決定事項3）。
   - 理由: `run_versus_autoplay` と同じ組み合わせにすると、同じ seed で同じ盤面の組になる。
3. 相手盤面の取り出し: `session.game(1 - me)`（const 参照）から `board()` を得て、`occupied_cells_for_evaluator(board)` で可視行の占有セルにする。描画は `opponent_board_layout` で外枠と1セルの大きさを求め、`opponent_cell_rects` で矩形へ写す。`visible_height` は `board.visible_height()` を渡す（隠し行を含まない）。
   - 理由: この順に既存 API がそろっている。新しい API は作らない。const 参照の読み取りなので、相手の盤面を変えない。
4. 入力: 自分の盤面への操作は `session.game(me)` の非 const 参照に対して行う。相手の参照には書き込まない。
   - 理由: `VersusSession` の仕様では、盤面の操作は `GameState` 側で行う。
5. 進行: 1 tick で、両プレイヤーの操作を適用してから `session.advance()` を1回呼び、その後に描画する。
   - 理由: `run_versus_autoplay` が1ラウンドごとに同じ順で呼んでいる。`advance` が両者の新しいロックを集計する。
6. KO と GARBAGE: KO は各盤面の `session.game(p).game_over()` で判定する。GARBAGE は `session.result(me).incoming_garbage` を使う。
   - 理由: `game_over()` は操作の直後に変わる。`result(p).defeated` は次の `advance` まで古いままになる。
7. 相手盤面に出すもの: 固定セル（`occupied_cells_for_evaluator` の結果）だけを出す。相手の操作中のミノ、ホールド、NEXT は初版では出さない。
   - 理由: `opponent_layout` の入力は占有セルだけで、相手の情報をどこまで出すかは設計されていない。
8. 位置: 相手盤面は画面の右上に縮小して置く（本書「実装の状況」の既存の記述と同じ）。
9. CPU の担当: `--versus` では両プレイヤーを CPU が動かす（CPU 対 CPU）。キー入力による対人操作は作らない。強さは CLI の既定値と同じ easy にする。
   - 理由: 対戦の CLI（`--versus`）の既定が easy で、SDL の表示を同じ規則にそろえるため。
10. 進行: 1フレームにつき両プレイヤーの操作を1件ずつ適用してから `advance` を1回呼び、その後に描画する。
   - 理由: 決定事項5の順序に従う。操作列は、新しいロックが出た時に盤面から作り直す（単独表示の `--cpu` と同じ規則）。

## 未確定の点

SDL2 側で決める事項です。現行の挙動を写すか、変えるかを、ここで決めます。

- 描画の方式（SDL_Renderer で矩形を描くか、テクスチャを使うか）。
- 文字の描画方法と、同梱するフォント（SDL_ttf などを使うかを含む）。現行は pygame の既定フォントです。
- 画面の大きさとセルの大きさ（現行は 1人用が 24px、対戦が 20px。既定値を継承するか）。
- NEXT の表示件数。現行は `next_pieces` の長さに従いますが、件数の既定値はこのページでは確認していません（推測: 設定や規則で決まる）。
- ゲームオーバーの表示。1人用は現行では描画が無く、対戦は `KO` の文字だけです。専用の画面を作るかを決めます。
- 再開、ポーズ、リスタートを作るかどうか。現行には無いと確認しました。
- キー入力の扱い。現行は `KEYDOWN` だけを使い、キーを離した時やキーリピートは扱っていません。SDL2 では、キーリピートや連続移動（DAS、ARR）を入れるかを決めます。
- 画面の更新と tick の同期。現行は固定の 60 fps で、フレームごとに 1 tick 進めています。SDL2 では vsync と論理 tick の関係を決めます。
- CLI のオプション（`--versus`、`--versus-cpu-level`、`--cpu-level`、`--player`、`--api-port`）を、SDL2 版でも同じ意味で残すかを決めます。
- 入力設定ファイル `input.json` の場所と形式（`UserData/Config`）を、C++ 版でも同じにするかを決めます。
- 対戦の攻撃や KO を、演出（アニメーション、効果音）付きで見せるかを決めます。現行は数値と文字だけです。
- 盤面の隠し行（`hidden_rows`）を、SDL2 版でも描画しない扱いにするかを決めます。
- 未確認: 相手の操作中のミノ、ホールド、NEXT を出すかどうか（[決定事項](#決定事項) 7 の見直し）。次の SDL 接続で、`opponent_layout` の入力を広げるかを決める必要がある。
- 未確認: 人間と CPU の対戦で、CPU 担当プレイヤーの操作をどこで作るか（`--versus-cpu-level` の扱い）。
- 確認済み: SDL の対戦表示の seed は `--seed N` で指定し、既定値は 1 にした（ベンチ CLI の `--seed` と同じ名前と既定値）。
- 確認済み: 対戦表示では `HeadlessRuntime` を使わず、`VersusSession` を直接操作する（`--versus` の描画経路）。単独表示は従来どおり `HeadlessRuntime` を使う。

合計 16 件です。

## 人間対CPUの入力検証

SDL のキー名の正規化を `app/sdl/key_input.cpp` に置き、画面と入力テストで共有する。
SDL の dummy 映像ドライバでキーイベントを投入し、既定割当の左移動が対戦フレームで
player 0 の操作中ミノに反映されることを CTest の
`kadoka_tetris_sdl_key_input_tests` で確認する。CPU 側が同じフレームで配置を完了していないことも検査する。
設定したキーを投入した場合の移動と、変更前のキーが操作に変換されないことも同じテストで確認する。
P キーで停止し、停止中の方向キーを無視して両盤面を保持することと、
再開後に入力が反映されることを SDL イベント注入で確認する。
初回のキー押下とリピートの判定は `is_initial_keydown` を画面とテストで共有し、
リピート付きの SDL イベントが操作列に追加されないことを確認する。

## DRAW の描画検証

勝者と引き分けの文字描画は `app/sdl/winner_text.cpp` を共有する。
`kadoka_tetris_sdl_draw_text_tests` は SDL のソフトウェアレンダラに DRAW を描き、
黄色の文字、黒い背景帯、帯の外側の画素を確認する。同時敗北のラベルは空文字として扱う。
