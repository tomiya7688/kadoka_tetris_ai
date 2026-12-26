# AIBackend transport設計（dynamic_library / network）

## 要約

- 目的: Issue #34 の「`dynamic_library` と `network` の AIBackend transport」について、比較した3案（dynamic_library、network、既存 JSONL の stdin/stdout）から1案を採用し、その接続方法と失敗時の扱いを定める。
- 状態: 提案
- 最終確認日: 2026-12-24
- 親ページ: [AI実行境界（AI Runtime Backend Boundary）](../ai-runtime-backend.md)
- 関連: [JSONL API仕様.md](JSONL%20API仕様.md)、[JSONL_TCP待ち受け.md](JSONL_TCP待ち受け.md)、[C++ Runtime C ABI](../cpp-runtime-c-abi.md)、[設計書の目次](../README.md)

採用案は **network** です。127.0.0.1 の TCP で、既存の `PersistentProcessAIBackend` と同じ「1行1 JSON」の要求と応答を流用します。新しい C ABI 関数は追加しません。`dynamic_library` は、AI 判断用の C ABI 関数を新設する必要があるため、本書では採用せず後続の検討に残します。よって本書は Issue #34 の `network` 部分の設計であり、`dynamic_library` の完了条件は満たしません。

## 背景と範囲

- 解決する問題: `AIBackendKind` には `dynamic_library` と `network` が定義済みですが、実 backend はまだありません。`FunctionAIBackend` は adapter だけで、transport の仕様がありません。
- 対象:
  - 3案の比較（利点、欠点、既存との整合）と採用案の理由。
  - 採用案の wire 協定、接続、timeout、切断と再接続、不正な応答の扱い。
  - 失敗時に canonical state へ action が届かないことの確認方法。
- 対象外:
  - `kt_submit_jsonl_line` の要求と応答の形式（正本は [JSONL API仕様.md](JSONL%20API仕様.md)）。
  - 待ち受け側の TCP サーバ（[JSONL_TCP待ち受け.md](JSONL_TCP待ち受け.md) の範囲）。本書の network は AI 側への接続（クライアント）です。
  - `dynamic_library` の ABI 設計。
  - 認証、暗号化、localhost 以外への接続。

## 既存の構成

| 対象 | 場所 | 現状 |
| --- | --- | --- |
| AI の境界 | `src/tetris/application/ai_backend.py` | `AIBackend.decide(game) -> AIProposal`。`AIBackendKind` は5種類 |
| 実行の入口 | `src/tetris/application/ai_runner.py` の `run_ai_turn()` | 提案の全 action を `Command` で検証してから投入する |
| 子プロセス transport | 同ファイルの `PersistentProcessAIBackend` | `external_process` と `script` の実装済み。stdin/stdout で1行1 JSON |
| 入力 API | `runtime/include/kadoka/tetris/runtime/c_api.h` | `kt_submit_jsonl_line`（操作の投入）と `kt_observe`（観測）。AI の判断を返す関数はない |

`FunctionAIBackend` は `dynamic_library` と `network` の kind を持つ adapter ですが、transport は持ちません。

## 比較する3案

### 案A: dynamic_library

同じプロセスに AI のライブラリを `ctypes` などで読み込み、関数を直接呼びます。

- 利点:
  - プロセス内の呼び出しなので、JSON への変換と pipe の往復がありません。
  - `c_api.h` の `kt_observation` は固定長の C 構造体で、`kt_observation_size` と `kt_abi_version` が既にあります。観測の受け渡しを構造体のままにできます。
- 欠点:
  - AI 判断用の C ABI 関数が `c_api.h` にありません。新しい関数と、action の出力形式を ABI として固定する必要があります。
  - プラグインの異常終了（segfault など）が本体の Tetris プロセスを落とします。
  - Windows の DLL と Linux の `.so` で読み込み方法が違います。
  - Python 側の `public_observation()`（dict）と `kt_observation`（構造体）の項目の対応は未確認です。
- 既存との整合:
  - `native` の性能経路に影響しません。
  - ABI のバージョン管理（`kt_abi_version`）と整合します。
  - 新しい ABI を追加するため、`c_api.h` の変更と設計書の更新が必要です。

### 案B: network（localhost TCP）

AI を別プロセス（または別マシン）で動かし、TCP で1行1 JSON の要求と応答をやり取りします。

- 利点:
  - AI のクラッシュや無限ループが本体を直接落としません。切断や timeout として扱えます。
  - 言語に依存しません。
  - 既存の `PersistentProcessAIBackend` と同じ「1行1 JSON」の協定をそのまま使えます（`type`、`request_id`、`observation`、`actions`、`diagnostics`）。新しい wire 形式は不要です。
  - `c_api.h` を変更しません。
- 欠点:
  - JSON の変換と socket の往復の分だけ遅くなります。localhost での往復時間は未計測です。
  - 切断、再接続、応答の取り違えを扱う必要があります。
  - 127.0.0.1 以外に接続すると、認証と暗号化がないため安全性が下がります（本書では対象外）。
- 既存との整合:
  - `AIBackendKind.NETWORK` の意味（execution/transport）と一致します。
  - 協定が `PersistentProcessAIBackend` と同じため、Python 参照実装と将来の C++ 実装で同じ wire 形式を使えます。
  - `native` の性能経路には影響しません。

### 案C: 既存 JSONL の stdin/stdout

`PersistentProcessAIBackend`（`external_process` と `script`）の既存 transport を使います。

- 利点:
  - 実装済みで、新しいコードが不要です。
  - テスト（既存の `external_process` 系）をそのまま利用できます。
- 欠点:
  - `network` の kind を満たしません。Issue #34 の `network` の完了条件に当たりません。
  - 「既存 JSONL」は [JSONL API仕様.md](JSONL%20API仕様.md) の `kt_submit_jsonl_line` とは別物です。前者は操作の投入、後者は AI の判断です。混同しないよう注意が必要です。
- 既存との整合:
  - 完全に整合しますが、Issue #34 の目的（新しい transport の実装）を満たしません。

### 比較の要約

| 観点 | 案A dynamic_library | 案B network | 案C 既存 JSONL |
| --- | --- | --- | --- |
| 新しい実装量 | 大（ABI と読み込み） | 中（socket client と timeout） | 0 |
| c_api.h の変更 | 必要 | 不要 | 不要 |
| 障害の分離 | 弱い（同一プロセス） | 強い（別プロセス） | 強い（別プロセス） |
| 呼び出しの遅さ | 最も小さい | 中（socket と JSON） | 中（pipe と JSON） |
| Issue #34 の kind | dynamic_library | network | external_process / script（既存） |
| 採否 | 後続検討 | 採用 | 不採用（kind を満たさない） |

## 採用案と理由

採用案は案B（network）です。理由は次の通りです。

1. Issue #34 の `network` を満たす唯一の案です。案Cは既存の kind の再利用で、新しい transport を作りません。
2. `c_api.h` を変えずに済みます。案Aは AI 判断用の C ABI を新設する必要があり、影響範囲が大きくなります。
3. 障害を別プロセスに閉じ込められます。timeout と切断を、`decide()` の失敗として扱えます。
4. 協定を `PersistentProcessAIBackend` と共有できます。Python 参照実装と将来の C++ 実装の差分を少なくできます。
5. `native` の性能経路は、どの案でも変わりません。`network` の kind は別の backend なので、`NativePlannerBackend` の経路に追加の処理を入れません。

採用案の性能（localhost の往復時間）は未計測です。計測してから、必要なら案Aを後続の課題として検討します。

## 採用案の設計

### 接続先

- 既定の接続先は `127.0.0.1` と、設定で指定するポートです。ポートの既定値は未確定です（未確認）。
- 接続先が `127.0.0.1` 以外の場合の扱いは未確定です。認証と暗号化がないため、初版では拒否する案を推奨します（提案）。

### wire 協定

`PersistentProcessAIBackend` と同じ協定を使います。1行に1つの UTF-8 JSON オブジェクトを書き、末尾は改行（LF）です。

要求:

```json
{"type":"decide","request_id":1,"observation":{"board":{},"active":{}}}
```

応答:

```json
{"type":"result","request_id":1,"actions":["move_left","hard_drop"],"diagnostics":{"source":"example"}}
```

- `request_id` は接続ごとに 1 から増やします。応答の `request_id` が要求と一致しなければ、応答を不正として扱います。
- `observation` は `public_observation(game)` の結果です。盤面と内部の乱数の状態は含みません。
- `actions` は意味的な action の文字列の配列です。空の配列は「行動しない提案」として扱います。
- `diagnostics` は文字列の組だけを許します。

### timeout と上限（提案値）

| 項目 | 提案値 | 根拠 |
| --- | --- | --- |
| 接続の timeout | 1.0 秒 | 未計測。localhost の接続を想定した値 |
| 応答の timeout | 5.0 秒 | `PersistentProcessAIBackend` の既定値と揃える |
| 1行の最大長 | 1 MiB | 未計測。盤面1件の JSON が収まる大きさとして提案 |

### 切断と再接続

- 接続は最初の `decide()` で行い、以後は同じ接続を使い回します。
- 応答の timeout、切断、応答の取り違え（`request_id` の不一致）が起きたら、接続を閉じて `decide()` で例外にします。
- 閉じた接続の遅れた応答が次の要求に混ざらないよう、timeout の後は必ず接続を捨てます。
- 再送は行いません。次の `decide()` で新しく接続します。
- 再接続の回数の上限は設けません。接続に失敗した `decide()` は例外にし、呼び出し側の方針（その手番を飛ばす等）に任せます。

### 不正な応答

- JSON として読めない、オブジェクトでない、`type` が `result` でない、`actions` が文字列の配列でない、`diagnostics` が文字列の組でない、のいずれかは `decide()` で例外にします。
- 不正な action 名（例: `teleport`）は、`decide()` では検査しません。`run_ai_turn()` が `Command` の検証で拒否します。

### canonical state への到達の防止

- 失敗（timeout、切断、不正な応答、不正な action）のいずれでも、`run_ai_turn()` は `session.submit()` を1回も呼びません。
- 根拠: `run_ai_turn()` は全 action の `Command` を作ってから投入します。`decide()` が例外を投げた場合は、`Command` を作る前に終わります。
- 検証: 失敗の種類ごとに、`session` の状態（`engine.tick` と `games[player]`）が変わらないことをテストで確認します（テストは未作成です）。

### 既存の Runner への接続

- `AIBackendKind.NETWORK` を持つ `NetworkAIBackend`（仮称）を `AIBackend` の子クラスとして追加します。`close()` は接続を閉じます。
- `run_ai_turn()` と `AIProposal` は変更しません。
- `FunctionAIBackend` の `network` 用の使い方は、この実装で置き換える予定です（置き換えの範囲は未確定です）。

## Python 参照実装と C++ Runtime の契約差分

- Python 参照実装: `NetworkAIBackend` は Python の application 層に置きます。C++ Runtime は AI の判断を持ちません。
- C++ Runtime: `c_api.h` は操作の投入と観測だけを公開します。C++ 側に network client が必要になっても、同じ協定を実装します。
- 差分（未確認）:
  - `public_observation()` の dict と `kt_observation` の項目の対応は、この設計では確認していません。
  - 乱数や次の手番の見え方が両者で同じかは未確認です。
  - 差分の一覧は、C++ 側の client を作る時点で作成します。

## テスト計画

| 項目 | 内容 | 状態 |
| --- | --- | --- |
| 正常系 | 要求と応答の `request_id` が一致し、`AIProposal` が返る | 未作成 |
| timeout | 応答が来ない場合に例外になり、接続が閉じられ、`session` が変わらない | 未作成 |
| 切断 | 途中で閉じられた場合に例外になり、次の `decide()` で再接続する | 未作成 |
| 不正な応答 | JSON 不正、`request_id` 不一致、型の違いで例外になり、action が投入されない | 未作成 |
| 不正な action | `teleport` を含む提案で `run_ai_turn()` が拒否し、一つも投入されない | 未作成 |
| 性能 | `native` の経路に追加の処理がないこと | 未計測 |

## トレードオフとリスク

- network は JSON と socket の分だけ遅くなります。AI の判断は手番ごとに1回なので、影響は限定的と考えます（未計測）。
- timeout の後に接続を捨てるため、遅い AI は毎回再接続のコストを払います。
- localhost の接続先に他のプロセスが待ち受けると、誤った AI に接続する危険があります。ポートの指定と確認の方法は未確定です。

## 未解決事項

- `dynamic_library` の ABI（AI 判断用の C 関数、action の出力形式）は未決定です。本書では採用しません。Issue #34 の `dynamic_library` の完了条件は未達です。
- localhost の往復時間、接続とタイムアウトの既定値は未計測です（未確認）。
- Othello と Shogi の sibling 側に network backend の既存の仕様があるかは未確認です。
- `public_observation()` と `kt_observation` の項目の対応は未確認です。
- 本書は [docs/README.md](../README.md) の目次に載せていません（目次の編集は対象外のため）。目次への登録は別の作業で行います。

## 検証

- 検査コマンド: `python3 tools/check_docs.py docs` と `python3 tools/check_links.py docs/機能説明/AIBackend_transport設計.md`。どちらも終了コード 0 であることを確認します。
- 目次への登録がないため、`check_docs.py` の到達性の警告が出る場合があります（警告のみ。`--strict` でなければ終了コードには影響しません）。
