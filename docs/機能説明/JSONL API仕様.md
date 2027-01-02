# JSONL API仕様

## 要約

- 目的: C ABI の `kt_submit_jsonl_line` に渡す1行の JSONL 要求と、そこから返る応答 JSON の形式、エラーの形式、sequence の扱いを定める。
- 状態: 提案
- 最終確認日: 2026-12-24
- 親ページ: [設計書の目次](../README.md)
- 関連: [C++ Runtime C ABI](../cpp-runtime-c-abi.md)、[C++ Headless Runtime](../cpp-headless-runtime.md)、[外部コマンド契約](../information/外部コマンド契約.md)

## 背景と範囲

- 解決する問題: JSONL 1行で操作を投入する経路の入力と応答の形式が、ヘッダのコメントと実装の両方に分かれている。本書を入出力の正本とする。
- 対象: `kt_submit_jsonl_line` の引数と戻り値、1行の要求 JSON の検査規則、応答 JSON の形式、sequence の進み方。
- 対象外: `kt_submit` と `kt_submit_many` による直接の操作投入、`kt_observe` による観測、`kt_advance` による tick の進行、JSON 文法そのもの（`json_min` の仕様）。

## 情報源

- `runtime/include/kadoka/tetris/runtime/c_api.h`: 関数宣言と、C ABI 側の引数・戻り値の説明。
- `runtime/src/c_api.cpp`: `kt_submit_jsonl_line` の実装。
- `runtime/src/jsonl_dispatch.cpp`: `handle_jsonl_line`（要求の受理、sequence の更新、応答の生成）。
- `runtime/src/jsonl_request.cpp`: `parse_jsonl_request`（要求の検査）と応答文字列の生成。

## 関数の仕様

`kt_submit_jsonl_line` は、改行を除いた1行の JSONL 要求を、既存の runtime へ1件の操作として投入し、応答 JSON を呼び出し側のバッファへ書きます。

```c
int32_t kt_submit_jsonl_line(kt_runtime* runtime, const char* line,
    uint32_t line_length, uint64_t* next_sequence, char* response,
    uint32_t response_capacity, uint32_t* response_length);
```

### 引数

| 引数 | 型 | 意味 |
| --- | --- | --- |
| `runtime` | `kt_runtime*` | `kt_create` で作成したハンドル。NULL 不可。同じハンドルへの同時呼び出しをしない |
| `line` | `const char*` | 改行を除いた1行の UTF-8 の JSONL 要求。NULL 不可。空文字列は `line_length` を 0 にして表す |
| `line_length` | `uint32_t` | `line` のバイト数 |
| `next_sequence` | `uint64_t*` | 呼び出し側が所有する次の sequence 番号。NULL 不可。成功時だけ 1 進む |
| `response` | `char*` | 応答 JSON を書く呼び出し側のバッファ。NULL 不可 |
| `response_capacity` | `uint32_t` | `response` のバイト数（NUL を含む） |
| `response_length` | `uint32_t*` | 応答のバイト数の出力先。NULL 不可 |

### 戻り値

| 戻り値 | 意味 | 書かれるもの |
| --- | --- | --- |
| `KT_OK` (0) | 応答を書いた。不正な JSON や範囲外の player も、応答が `{"ok":false,...}` になるだけで `KT_OK` を返す | `response`（NUL 終端）と `response_length`（NUL を除く長さ） |
| `KT_INVALID_ARGUMENT` (1) | `runtime`・`line`・`next_sequence`・`response`・`response_length` のどれかが NULL | 何も書かない |
| `KT_OUT_OF_RANGE` (2) | 応答バッファが足りない、または `response_capacity` が 26 未満 | `response_length` に必要長（NUL を含む）。`response` は書かない |
| `KT_OUT_OF_MEMORY` (3) | 内部で例外が発生し、メモリ不足に分類された | 戻り値の詳細は未規定 |
| `KT_INTERNAL_ERROR` (4) | 内部で例外が発生し、その他の内部エラーに分類された | 戻り値の詳細は未規定 |

`response_capacity` が 26 未満の場合は、要求を読まずに `response_length` へ 26 を書いて `KT_OUT_OF_RANGE` を返します。runtime と `next_sequence` は変わりません。

## 処理の順序

1. NULL の引数を検査する。NULL があれば `KT_INVALID_ARGUMENT` を返す。
2. `response_capacity` が 26 未満なら、状態を変えずに `KT_OUT_OF_RANGE` を返す。
3. `handle_jsonl_line` で1行を処理する。
4. 応答と NUL 終端が `response_capacity` に収まれば、応答を書く。収まらなければ必要長だけを返す。

`handle_jsonl_line` は、要求の検査に失敗したときはエラー応答だけを返し、runtime と sequence を変えません。検査に成功したときだけ、現在 tick と `next_sequence` を付けた操作を runtime へ投入し、`next_sequence` を 1 進め、成功応答を返します。

## 要求の形式

1行に、次の形式の JSON オブジェクトを1つ書きます。

```json
{"player": 0, "action": "move_left"}
```

### フィールド

| フィールド | 型 | 必須 | 規則 |
| --- | --- | --- | --- |
| `player` | 整数 | はい | 0 以上 `INT_MAX` 以下。小数・真偽値・文字列・負数は拒否する。runtime の player 数未満であること |
| `action` | 文字列 | はい | 下の7種類のいずれか |

他のフィールド名は拒否します。`player` と `action` 以外のキーがあると、要求全体を拒否します。

### action の値

| JSONL の値 | 操作 |
| --- | --- |
| `move_left` | 左へ移動 |
| `move_right` | 右へ移動 |
| `rotate_cw` | 時計回りに回転 |
| `rotate_ccw` | 反時計回りに回転 |
| `soft_drop` | ソフトドロップ |
| `hard_drop` | ハードドロップ |
| `hold` | ホールド |

action の値は**大文字小文字を区別する完全一致**で照合します。前後の空白は許しません。詳しくは後の「既知の不一致」を参照してください。

## 要求の検査順序

`parse_jsonl_request` は次の順で検査し、最初に失敗した規則の応答を返します。

1. 空白だけの行（空文字列を含む）を拒否する。
2. JSON として読めない行を拒否する。
3. JSON の値がオブジェクトでなければ拒否する。
4. `player` と `action` 以外のフィールドがあれば拒否する。
5. `player` または `action` がなければ拒否する。
6. `player` が整数で、0 以上 `INT_MAX` 以下でなければ拒否する。
7. `action` が文字列で、7種類のいずれかでなければ拒否する。
8. handle 側で、`player` が runtime の player 数以上なら拒否する。

手順1〜7の失敗は、要求の解析で拒否されます。手順8は解析の後に判定されます。

## 応答の形式

応答は1行の JSON です。改行は含みません。

### 成功応答

```json
{"ok":true,"queued":true}
```

成功応答は 25 バイトです。NUL を含めると 26 バイトなので、`response_capacity` が 26 以上あれば必ず収まります。

### エラー応答

```json
{"ok":false,"error":"メッセージ"}
```

`error` の値は、次のいずれかです。

| 原因 | `error` の値 |
| --- | --- |
| 空白だけの行、または空文字列 | `input action must not be empty` |
| JSON として読めない | `invalid input action JSON: ` に、JSON 解析器のメッセージを続けた文字列 |
| オブジェクトでない | `input action must be an object` |
| 未知のフィールドがある | `unknown input action fields: ` に、未知のキー名を昇順に `, ` で連結した文字列 |
| 必須フィールドがない | `missing input action fields: ` に、不足したフィールド名（`player` と `action`）を昇順に `, ` で連結した文字列 |
| `player` が整数でない、または範囲外 | `player must be a nonnegative integer` |
| `action` が文字列でない、または7種類にない | `unknown action` |
| `player` が runtime の player 数以上 | `player が範囲外です` |

エラー応答の文字列は、`"`・`\`・改行・復帰・タブを `\"`・`\\`・`\n`・`\r`・`\t` にエスケープします。それ以外の制御文字（0x00〜0x1F）は `\u00XX` の形式にします。UTF-8 のバイト列は、そのまま書きます。

## sequence の扱い

- `next_sequence` は呼び出し側が所有します。runtime は sequence を保持しません。
- 成功時だけ `next_sequence` を 1 進めます。投入された操作には、進める前の値が付きます。
- エラー応答（`{"ok":false,...}`）、`KT_OUT_OF_RANGE`、`KT_INVALID_ARGUMENT` の場合は、sequence を進めません。
- エラー応答は副作用がないため、再試行しても二重投入になりません。バッファ不足で `KT_OUT_OF_RANGE` になった場合も、同じ要求を再試行してかまいません。
- 同じ runtime に対して番号の重複を防ぐのは呼び出し側の責任です。

## 観測の項目

本節は、公開される観測（C++ の `PlayerObservation`、`runtime/include/kadoka/tetris/runtime/observation.hpp`）と、C ABI の `kt_observation`（`c_api.h`）の項目の対応を定めます。`kt_observe` 自体の要求の形式ではありません。

- 対応の正: 公開観測の項目は、`kt_observation` の項目と値が一致すること。対応がない差分は、下の表の理由で設計どおりとすること。
- 検査: `tests_cpp/observation_test.cpp` が対応表と差分の一覧を固定し、盤面の範囲とネクストの件数を検査する。値の一致は `tests_cpp/c_api_test.cpp` の `check_snapshot` が検査する。

| 公開観測の項目 | kt_observation の項目 | 区分 | 理由 |
| --- | --- | --- | --- |
| `board.locked_cells` | `locked_cells[200]` | 同じ | 行優先の 0 / 1 のバイト列。隠し行は出さない |
| `board.active_cells` | `active_cells[200]` | 同じ | 同上 |
| `board.width`、`board.height` | 無し（固定 10 x 20） | 差分（設計） | ABI v1 の盤面は既定の 10 x 20 に固定し、配列の大きさに含める |
| `active_piece`（kind、x、y、rotation） | `active_kind`、`active_x`、`active_y`、`active_rotation` | 同じ | 操作中のミノが無いとき `active_kind` は -1 |
| `hold_piece` | `hold_kind` | 同じ | ホールドが無いとき -1 |
| `hold_used`、`game_over`、`back_to_back_active` | 同名 | 同じ | 値は 0 / 1 |
| `lines`、`combo`、`pieces_locked` | 同名 | 同じ | 整数 |
| `next_pieces`（件数可変） | `next_pieces[5]` | 差分（設計） | ABI v1 は先頭 5 件だけを出す。公開観測の件数は 5 以上であることを検査する |
| 無し | `tick` | 差分（設計） | runtime 全体の時刻で、プレイヤー単位の観測ではない |

- 差分の判断: 盤面の寸法と隠し行は、ABI の固定配列の大きさと「隠し行は出さない」という `c_api.h` の規則に従う。`tick` は runtime 単位の値なので、プレイヤー単位の `PlayerObservation` には含めない。
- 検査の範囲: 開始状態から終了まで進めた各局面で、盤面が 10 x 20 の内側にあること、ネクストが 5 件以上あること、操作中のミノの有無と `game_over` が一致することを確かめる。

## 対戦結果

本節は、対戦1局の結果（勝者と引き分け）を JSONL API の応答へ載せる仕様の予定を定めます。現状の JSONL API には対戦結果の応答項目が無く、以下の `winner` と `draw` はすべて未実装です。

### 現状の応答項目

`runtime/src/jsonl_dispatch.cpp` の `handle_jsonl_line` と、`jsonl_request.cpp` の応答生成を根拠にします。

| 応答 | 項目 | 型 | 状態 |
| --- | --- | --- | --- |
| 成功応答 | `ok` | 真偽値（常に `true`） | 実装済み |
| 成功応答 | `queued` | 真偽値（常に `true`） | 実装済み |
| エラー応答 | `ok` | 真偽値（常に `false`） | 実装済み |
| エラー応答 | `error` | 文字列 | 実装済み |
| 対戦結果 | `winner` | 整数または null | 未実装 |
| 対戦結果 | `draw` | 真偽値 | 未実装 |

- 現状の応答項目は 4 項目（成功応答 2、エラー応答 2）です。対戦結果の項目は 0 件です。
- 現状の要求は `player` と `action` だけを受け付け、応答は操作を投入したことだけを返します。局の終了や勝敗は応答に含みません。
- 勝敗の材料は、観測の `game_over`（`kt_observation` の `game_over`）だけです。
- 参考: C++ の `runtime/include/kadoka/tetris/runtime/versus_autoplay.hpp` の `VersusAutoplayResult` は `winner`（`std::optional<int>`、empty なら引き分け）を持ちます。これは自動対戦の結果型で、JSONL の応答ではありません。

### 追加する項目（応答の形は実装済み・JSONL 経路への接続は未実装）

対戦が終了した時の応答に、次の2項目を載せます。既存の応答項目（`ok`、`error`）と同じく、JSON のキーは小文字の snake_case とし、真偽値は JSON の `true` / `false` で書きます。応答は `{"ok":true,"winner":N|null,"draw":bool}` の平らな形で、`versus` で包むことも、`ticks_used` を載せることもしません（`ticks_used` はベンチの JSON にだけ残ります）。

| 項目 | 型 | 値 | 状態 |
| --- | --- | --- | --- |
| `winner` | 整数または null | 勝者のプレイヤー番号。`0` か `1`。引き分けなら `null` | 実装済み（`versus_response_to_json`。`handle_jsonl_line` から接続済み、S106） |
| `draw` | 真偽値 | 引き分けなら `true`、勝者がいれば `false` | 実装済み（`versus_response_to_json`。`handle_jsonl_line` から接続済み、S106） |

- 規則: `draw` が `true` のとき `winner` は `null`、`draw` が `false` のとき `winner` は `0` か `1` とします。不正な勝者番号は `std::invalid_argument` になります。
- 要求の形: `{"action":"versus_result","seed":N,"max_pieces":N}`。`seed` は 0 以上の整数、`max_pieces` は 1 以上 INT_MAX 以下の整数です。`player` は不要です。それ以外のフィールドは拒否します。
- 実行: `handle_jsonl_line`（`runtime/src/jsonl_dispatch.cpp`）が `parse_versus_result_request` で判定し、`run_versus_autoplay` で 1 局走らせます。強さは Easy（ベンチマークの既定と同じ）に固定します。要求に強さは含めません。ランタイムの状態と sequence は変えません。
- 注意: 対戦は TCP の排他（runtime_mutex）の内側で実行するため、ピース数が多いと他の要求を待たせます。

### 利用者向けの例（応答の形）

対戦が player 0 の勝ちで終わった時の応答の例です。関数の出力と完全一致することをテストで確かめています（`tests_cpp/versus_response_test.cpp`）。

```json
{"ok":true,"winner":0,"draw":false}
```

## 既知の不一致

以前、実装とソースのコメントの間に次の2件の食い違いがありました。どちらも解消済みです。本書は実装の動作を正とします。

| 項目 | 解消後の状態 | 判断と理由 |
| --- | --- | --- |
| action の照合 | 大文字小文字・前後の空白を区別する完全一致 | コードを正とした。既存のテストと仕様の規則に合い、コメントの「区別しない」は誤記だった |
| ヘッダのファイル名 | `c_api.h` | 仕様書を実態に合わせた。実在するヘッダは `c_api.h` で、`c_api.hpp` は存在しない |

## 検証

- 正常系: 有効な要求で `{"ok":true,"queued":true}` が返り、`next_sequence` が 1 進むこと。
- 異常系: 不正な要求ごとに、上の `error` の値が返り、`next_sequence` と runtime が変わらないこと。`response_capacity` が 25 以下なら `KT_OUT_OF_RANGE` と `response_length` = 26 が返ること。
- 完了条件: 上の不一致の2件が解消済みであること（解消後の状態は「既知の不一致」の表を参照）。
- 検査コマンド: `python3 tools/check_docs.py docs` と `python3 tools/check_links.py docs/機能説明/JSONL API仕様.md`。

## 関連資料

- 関数の宣言と、C ABI 側の説明: `runtime/include/kadoka/tetris/runtime/c_api.h`
- 実装: `runtime/src/c_api.cpp`、`runtime/src/jsonl_dispatch.cpp`、`runtime/src/jsonl_request.cpp`
- 関連機能: [C++ Runtime C ABI](../cpp-runtime-c-abi.md)、[外部コマンド契約](../information/外部コマンド契約.md)
