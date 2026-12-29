# Python学習bridge

## 要約

- 目的: Issue #37 で、Python 学習層が C++ Tetris Runtime を呼ぶための bridge の設計を定めます。学習側から見た入出力、既存の JSONL API と C ABI の使い分け、比較した2案と採用案を示します。
- 状態: 提案（採用案は in-process C ABI ですが、正式な転送方式は計測後に確定します）
- 最終確認日: 2026-12-24
- 親ページ: [設計書の目次](../README.md)
- 関連: [Python学習bridge設計](../python-learning-bridge.md)、[JSONL API仕様](JSONL%20API仕様.md)、[C++ Runtime C ABI](../cpp-runtime-c-abi.md)、[C++可視Observation](../cpp-visible-observation.md)、[C++ Runtimeベンチマーク](../cpp-runtime-benchmark.md)

## 背景と範囲

- 解決する問題: Python 学習層は、C++ Runtime の盤面を観測し、行動を投入し、tick を進める必要があります。JSONL API は投入だけを扱い、観測を返しません。学習側が使う入出力の経路を1つに定めないと、実装と検証の方針が分かれます。
- 対象: 学習側が使う入出力、JSONL API と C ABI の役割分担、転送方式の比較と採用、未決定の点。
- 対象外: JSONL 1行の文法と応答の詳細（[JSONL API仕様](JSONL%20API仕様.md)が正本）、C ABI の関数ごとの仕様（[C++ Runtime C ABI](../cpp-runtime-c-abi.md)が正本）、観測項目の定義（[C++可視Observation](../cpp-visible-observation.md)が正本）、GUI と native gameplay の経路。
- 本書は Python 学習側の観点で書きます。転送方式の正本は [Python学習bridge設計](../python-learning-bridge.md) です。本書と食い違う場合は、そちらの計測方針を優先します。

## 学習側から見た入出力

学習側は1 tick ごとに次の順で Runtime を使います。

1. 観測: 対象 player の可視状態を `observe` で受け取る。盤面 mask、active ミノ、hold、NEXT、tick、進行 metadata を含む。
2. 決定: Python の policy が、意味的な action 名の列を選ぶ。
3. 投入: `submit` で、観測時の tick と連番 sequence を付けて action 列を登録する。
4. 進行: `advance` で tick を進め、処理された tick と command 数を受け取る。

| 方向 | 内容 | 形式 | 責務 |
| --- | --- | --- | --- |
| Runtime → 学習側 | 可視 observation | C ABI の `kt_observation` を copy した値 | C++ が copy し、Python は native memory を参照しない |
| 学習側 → Runtime | action 列の提案 | action 名（`move_left` など7種類）と tick、sequence | C++ が検証し、通らなければ登録しない |
| Runtime → 学習側 | 進行結果 | processed tick、command 数 | C++ が返す |

- 学習側は盤面を書き換えません。提案は C++ の検証を通った場合だけ適用されます。
- 隠し行、bag、RNG の内部状態は学習側へ渡しません。
- 同じ seed、設定、入力列からは、同じ observation と行動の trace が得られる必要があります。
- 並列 worker は、それぞれ独立した Runtime を持ちます。Runtime のハンドルを worker 間で共有しません。

## JSONL API と C ABI の役割分担

`kt_submit_jsonl_line` は C ABI の1関数として既に存在します。ただし、JSONL API は1行の要求で1件の action を投入する関数です。観測は含みません。そのため、学習側の1 tick の流れ全体は JSONL API だけでは完結しません。

| 機能 | JSONL API（`kt_submit_jsonl_line`） | 構造体 API（`kt_observe`、`kt_submit`、`kt_submit_many`、`kt_advance`） |
| --- | --- | --- |
| 観測 | 対象外 | 対象（`kt_observe`、`kt_observe_many`） |
| 投入 | 1行に1件、文字列の JSON を解析 | 配列で一括投入、atomic に検証 |
| 進行 | 対象外 | 対象（`kt_advance`） |
| 応答 | JSON 文字列 | status とバッファ |

- JSONL API の仕様は [JSONL API仕様](JSONL%20API仕様.md) が正本です。その要求形式と sequence の扱いを、学習側の投入経路でも同じに使います。
- 学習 bridge の既定経路は構造体 API です。JSONL API は、検査用の補助と、1件ずつ投入する経路の比較対象として使います。

## C ABI の使い方（学習側）

学習側は、生成済みの共有ライブラリを `ctypes` で読み込みます。次の順で呼びます。

1. `kt_abi_version()` と `kt_observation_size()` を照合する。一致しなければエラーにする。
2. `kt_create(seeds, count, &runtime)` でハンドルを作る。seed は 1〜64 件。成功ごとに `kt_destroy` を1回だけ呼ぶ。
3. `kt_observe` または `kt_observe_many` で観測を受け取る。出力バッファは呼び出し側が所有する。
4. `kt_submit` または `kt_submit_many` で action 列を登録する。失敗時は全体が登録されない。
5. `kt_advance` で tick を進める。
6. 終了時に `kt_destroy` を呼ぶ。

- 同じハンドルへの呼び出しは直列化します。独立した worker は独立したハンドルを持ちます。
- 学習 API（`NativeRuntime`）は `with` 文または `close()` で解放します。
- 構造体は固定幅の整数だけを使い、自然 alignment と cdecl で呼びます。bitness や packing が異なる共有ライブラリは混ぜません。
- 観測の copy は C++ 側の責務です。Python 側は `bytes` と `tuple` の値として受け取り、native memory への参照を保持しません。

## 比較した案

本書は、次の2案を比較します。どちらも Python 学習側の入出力を満たす案です。

### 案A: in-process C ABI と ctypes

- 概要: 共有ライブラリを同じプロセス内で `ctypes` から呼びます。観測と投入は構造体で受け渡します。
- 利点:
  - プロセス間通信の往復がなく、呼び出しごとの転送費用が小さい。
  - 観測と投入と進行を、同じ型付き API で扱える。
  - `kt_observe_many` と `kt_submit_many` で、関数呼び出しの回数を減らせる。
  - Python の拡張モジュールのビルドや、CPython のバージョンに依存しない。
- 欠点・リスク:
  - ABI の境界で、lifetime、NULL、buffer 長、bitness の検査を Python 側で正しく行う必要がある。
  - 誤ったポインタに対する安全性は C ABI が保証しない。
  - 同じプロセス内で異常終了すると、学習プロセスも止まる。

### 案B: 永続 JSONL プロセス

- 概要: Runtime を持つ子プロセスを1つ起動し、stdin と stdout で1行の JSON を往復させます。投入は JSONL API の形式を使います。
- 利点:
  - プロセスを分離できるので、Runtime の異常が学習プロセスへ直接及ばない。
  - 既存の JSONL API の仕様と検査（[JSONL API仕様](JSONL%20API仕様.md)）をそのまま使える。
  - 言語や実行環境の制約が少ない。
- 欠点・リスク:
  - 観測を JSON 文字列で返す追加の形式が必要になる。JSONL API は観測を返さないため、新しい仕様を別に定める必要がある。
  - 1件ずつの文字列解析と pipe の copy が、呼び出しごとに発生する。
  - 子プロセスの起動、終了、再起動、stdout の混在の管理が必要になる。

### 比較の要点

| 観点 | 案A（in-process C ABI） | 案B（永続 JSONL プロセス） |
| --- | --- | --- |
| 観測の経路 | 既存の `kt_observe` を使う | 新しい JSON 形式を別に定める必要がある |
| 呼び出しごとの費用 | 小さい（関数呼び出し） | 大きい（文字列化と pipe の copy） |
| 異常の分離 | 弱い（同一プロセス） | 強い（別プロセス） |
| 既存資産 | ABI v1 と学習 API の草案がある | JSONL API の仕様と検査がある |
| 配布 | 共有ライブラリの配布が必要 | Runtime の実行ファイルの配布が必要 |

## 採用案と理由

採用案は **案A（in-process C ABI と ctypes）** です。理由は次のとおりです。

1. 学習の1 tick には観測が必要です。JSONL API は観測を返さないため、観測を含む経路は構造体 API で揃えるのが一貫しています。
2. 学習は同じ workload を何度も繰り返します。呼び出しごとの費用が小さい案A の方が、計測の前提として自然です。
3. ABI v1 と `kt_observe_many`、`kt_submit_many` が既にあり、ctypes の学習 API も草案として存在します。
4. 案B の利点である異常の分離は、学習 worker をプロセス単位で分けることで補えます。

ただし、採用は暫定です。[Python学習bridge設計](../python-learning-bridge.md)が定めるとおり、転送方式は同じ workload での計測後に確定します。計測で案A の費用が問題になった場合は、案B を再検討します。

## 未決定の点

| 項目 | 現状 | 決める条件 |
| --- | --- | --- |
| 正式な転送方式 | 案A を暫定採用 | 同じ Release build、同じ seed、同じ policy での paired 計測 |
| worker 並列の拡張性 | 未計測 | 複数 worker の計測結果 |
| Windows と Linux の配布 | 共有ライブラリの配布方法は未確定 | 配布手順と CI の検証結果 |
| 案B の観測形式 | 未定義 | 案B を採用または比較対象にする場合に定義する |
| JSONL の大文字小文字の扱い | 実装は大文字小文字を区別する。ソースのコメントと食い違う | [JSONL API仕様](JSONL%20API仕様.md)の既知の不一致の解消 |

## 検証

- 文書の検査: `python3 tools/check_docs.py docs` と `python3 tools/check_links.py docs/機能説明/Python学習bridge.md` が終了コード 0 で終わること。
- 実装の検証（別作業）: 固定 seed の trace 一致、不正な提案の拒否、独立 worker の状態分離、共有ライブラリの配布 smoke。これらは [Python学習bridge設計](../python-learning-bridge.md) の実装手順に従います。

## 関連資料

- 学習 API の草案: `src/tetris/learning/native_runtime.py`
- C ABI の宣言: `runtime/include/kadoka/tetris/runtime/c_api.h`
- 比較 benchmark: [C++ Runtimeベンチマーク](../cpp-runtime-benchmark.md)
