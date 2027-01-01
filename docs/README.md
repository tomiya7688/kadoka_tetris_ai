# 設計書

> 状態: 最新 / 最終確認日: 2026-12-19 / 正本: このディレクトリ（日本語）

## このページの使い方

- まず読む: [兄弟プロジェクト連携方針](sibling-project-alignment.md)と[簡単な設計書](設計書.md)
- 機能を変更する: 下の「機能別設計」の表から該当行を選んでください。
- 設計書の書き方と検査: [設計書ルール](../.claude/cloud-rules/DESIGN_DOCS_RULES.md)

## 正本と更新ルール

- 設計の正本はこのディレクトリです。他の場所には要約とリンクだけを置きます。
- 設計を変えたら、同じ作業でこの目次と該当文書を更新し、最終確認日を直します。
- 設計書ルールは [DESIGN_DOCS_RULES.md](../.claude/cloud-rules/DESIGN_DOCS_RULES.md) を参照してください。

## 全体設計

| 文書 | 何が分かるか |
| --- | --- |
| [兄弟プロジェクト連携方針](sibling-project-alignment.md) | 概要、システム境界、連携方針 |
| [コンテキスト経路](context-routing.md) | 実行時の流れ（人間とAIの共通経路） |
| [C++ Core移行](cpp-core-migration.md) | 構成と移行順序 |
| [簡単な設計書](設計書.md) | 全体の簡易設計 |
| [実装手順](実装手順.md) | 実装順序と配布方針 |

データ・永続化、横断品質の専用章は対象外です。

## 機能別設計

| 機能 | 何が分かるか | 設計書 | 状態 | 最終確認日 |
| --- | --- | --- | --- | --- |
| AIモデルメタデータ | AIモデルのメタデータの扱い | [AIモデルメタデータ.md](AIモデルメタデータ.md) | 提案 | 2026-12-19 |
| 開発AI用チートシート | 開発AIが守る要点の早見表 | [AI用チートシート.md](AI用チートシート.md) | 提案 | 2026-12-19 |
| CPUベンチマーク | CPUの性能計測 | [CPUベンチマーク.md](CPUベンチマーク.md) | 実装済み | 2026-12-19 |
| AI実行境界 | AIBackendとコマンド検証の境界 | [ai-runtime-backend.md](ai-runtime-backend.md) | 提案 | 2026-12-19 |
| CI信頼設定 | CIランナーの対象CA除外 | [ci-trust-remediation.md](ci-trust-remediation.md) | 提案 | 2026-12-19 |
| コンテキスト経路 | 人間とAIが同じ状態遷移を通る経路 | [context-routing.md](context-routing.md) | 提案 | 2026-12-19 |
| C++ Core移行 | 権威的な状態とルールのC++移行 | [cpp-core-migration.md](cpp-core-migration.md) | 提案 | 2026-12-19 |
| C++ Headless Runtime | 決定論的なコマンド実行層 | [cpp-headless-runtime.md](cpp-headless-runtime.md) | 実装済み | 2026-12-19 |
| C++メモリ安全検査 | メモリ安全性の検査 | [cpp-memory-safety.md](cpp-memory-safety.md) | 実装済み | 2026-12-19 |
| C++到達不能コード検査 | C++の到達不能コード検査 | [cpp-reachability.md](cpp-reachability.md) | 実装済み | 2026-12-19 |
| C++ Runtimeベンチマーク | Runtimeの性能計測 | [cpp-runtime-benchmark.md](cpp-runtime-benchmark.md) | 実装済み | 2026-12-19 |
| C++ Runtime C ABI | C ABI候補の仕様 | [cpp-runtime-c-abi.md](cpp-runtime-c-abi.md) | 提案 | 2026-12-19 |
| JSONL API仕様 | kt_submit_jsonl_line の1行要求・応答の形式、エラー、sequence の扱い | [機能説明/JSONL API仕様.md](機能説明/JSONL%20API仕様.md) | 提案 | 2026-12-24 |
| 単独モード得点 | 単独モードの消去得点の規則（未検証の値を明記） | [機能説明/単独モード得点.md](機能説明/単独モード得点.md) | 提案 | 2026-12-24 |
| 単独レベル | 単独モードのレベルを消去行数から求める式（仮定・未検証を明記） | [機能説明/単独レベル.md](機能説明/単独レベル.md) | 提案 | 2026-12-24 |
| C++可視Observation | 学習consumer向けの可視状態 | [cpp-visible-observation.md](cpp-visible-observation.md) | 提案 | 2026-12-19 |
| 整形 | 変更ファイルの整形手順 | [formatting.md](formatting.md) | 提案 | 2026-12-19 |
| GitHubリポジトリ | リポジトリ情報 | [information/github_repository.md](information/github_repository.md) | 提案 | 2026-12-19 |
| コア状態遷移 | 盤面とミノの状態遷移 | [information/コア状態遷移.md](information/コア状態遷移.md) | 提案 | 2026-12-19 |
| 外部コマンド契約 | 外部から入力するコマンドの契約 | [information/外部コマンド契約.md](information/外部コマンド契約.md) | 提案 | 2026-12-19 |
| Python学習ブリッジ | Python学習側との橋渡し | [python-learning-bridge.md](python-learning-bridge.md) | 提案（転送方式は計測後に選ぶ） | 2026-12-19 |
| Python学習bridge（Issue #37） | 学習側の入出力、JSONL APIとC ABIの使い分け、比較案と採用案 | [機能説明/Python学習bridge.md](機能説明/Python学習bridge.md) | 提案（採用案は暫定） | 2026-12-24 |
| GPU学習 | デバイス選択、精度、勾配累積、チェックポイント、メモリ不足時の対策の順序（GPU実機は未検証） | [機能説明/GPU学習.md](機能説明/GPU学習.md) | 提案（実機未検証） | 2026-12-24 |
| Python到達不能コード検査 | Pythonの到達不能コード検査 | [python-reachability.md](python-reachability.md) | 実装済み | 2026-12-19 |
| PythonのCA監査 | CA bundleとTLS信頼の確認 | [python-trust.md](python-trust.md) | 実装済み | 2026-12-19 |
| 兄弟プロジェクト連携 | 兄弟プロジェクトとの連携方針 | [sibling-project-alignment.md](sibling-project-alignment.md) | 提案 | 2026-12-19 |
| コーディングルール | コーディングの基本ルール | [コーディングルール.md](コーディングルール.md) | 提案 | 2026-12-19 |
| コーディング規約 | 命名など詳細な規約 | [コーディング規約.md](コーディング規約.md) | 提案 | 2026-12-19 |
| レビュー基準 | レビューで見る観点 | [レビュー基準.md](レビュー基準.md) | 提案 | 2026-12-19 |
| ワークフロー | 開発予定の記述手順 | [ワークフロー/ワークフロー.md](ワークフロー/ワークフロー.md) | 提案 | 2026-12-19 |
| クラス図 | クラス構成 | [図表/クラス図.md](図表/クラス図.md) | 提案 | 2026-12-19 |
| コンポーネント図 | コンポーネント構成 | [図表/コンポーネント図.md](図表/コンポーネント図.md) | 提案 | 2026-12-19 |
| シーケンス図 | 処理の流れ | [図表/シーケンス図.md](図表/シーケンス図.md) | 提案 | 2026-12-19 |
| 実装手順 | 実装の順序と配布方針 | [実装手順.md](実装手順.md) | 提案 | 2026-12-19 |
| 対戦CPU | 対戦用標準CPU | [対戦CPU.md](対戦CPU.md) | 提案 | 2026-12-19 |
| 対戦UIと可視Observation | 対戦画面とAI観測 | [対戦UIと可視Observation.md](対戦UIと可視Observation.md) | 実装済み | 2026-12-19 |
| 標準CPU評価重み | 評価関数の重み | [標準CPU評価重み.md](標準CPU評価重み.md) | 実装済み | 2026-12-19 |
| TETR.IO準拠ルール | 準拠するルール | [機能説明/TETRIO準拠ルール.md](機能説明/TETRIO準拠ルール.md) | 提案 | 2026-12-19 |
| モンテカルロ探索 | 可視NEXT版の探索 | [機能説明/モンテカルロ探索.md](機能説明/モンテカルロ探索.md) | 実装済み | 2026-12-19 |
| 対戦攻撃ルール | 攻撃と相殺のルール | [機能説明/対戦攻撃ルール.md](機能説明/対戦攻撃ルール.md) | 提案 | 2026-12-19 |
| 評価関数AI | 初期版の評価器 | [機能説明/評価関数AI.md](機能説明/評価関数AI.md) | 実装済み | 2026-12-19 |
| 簡単な設計書 | 全体の簡易設計 | [設計書.md](設計書.md) | 提案 | 2026-12-19 |
| 評価者フィードバック | 評価者からの意見 | [評価/評価者からのフィードバック.md](評価/評価者からのフィードバック.md) | 提案 | 2026-12-19 |
| 開発予定 | 対戦テトリスの開発計画 | [開発予定.md](開発予定.md) | 提案 | 2026-12-19 |
| 重力とロック待ち | 固定tickの自然落下と、接地後のロック待ちの規則 | [機能説明/重力とロック待ち.md](機能説明/重力とロック待ち.md) | 提案 | 2026-12-19 |
| 配布入口の切替計画 | 旧Python版から C++ 版へ配布を切り替える移植範囲と順序 | [機能説明/配布入口の切替計画.md](機能説明/配布入口の切替計画.md) | 提案 | 2026-12-20 |
| 配布フォルダ差分 | 旧版（PyInstaller）と C++ 版の配布フォルダの構成の差 | [機能説明/配布フォルダ差分.md](機能説明/配布フォルダ差分.md) | 提案 | 2026-12-28 |
| SDL2 画面設計 | SDL2 で作り直す画面の構成、描画要素、入力の流れ | [機能説明/SDL2画面設計.md](機能説明/SDL2画面設計.md) | 提案 | 2026-12-20 |
| CPU 移植範囲 | 旧Python CPU の C++ 代替範囲と段階的な移植順 | [機能説明/CPU移植範囲.md](機能説明/CPU移植範囲.md) | 提案 | 2026-12-23 |
| 未検証の値一覧 | 「未検証」「未確認」の値を 1 箇所にまとめた索引（19 件）と、その出典の種類 | [機能説明/未検証の値一覧.md](機能説明/未検証の値一覧.md) | 提案 | 2026-12-28 |
| CPU ベンチマーク移植 | 旧Python の CPU ベンチマークの機能、出力、テストの期待値と、C++ 移植の範囲 | [機能説明/CPUベンチマーク移植.md](機能説明/CPUベンチマーク移植.md) | 提案 | 2026-12-23 |
| CPU ベンチ評価 | C++ CPU ベンチマーク CLI の easy・hard 各1ゲームの実行時間と結果、hard が遅い原因（探索の範囲）と改善案 | [機能説明/CPUベンチ評価.md](機能説明/CPUベンチ評価.md) | 提案 | 2026-12-24 |
| 設定ファイル読込 | input.json・standard_cpu.json の読込、検証、既定値の書出し | [機能説明/設定ファイル読込.md](機能説明/設定ファイル読込.md) | 提案 | 2026-12-20 |
| CPU の Hold 判断 | CPU に Hold を選ばせる判断の設計 | [機能説明/CPU_Hold判断.md](機能説明/CPU_Hold判断.md) | 提案 | 2026-12-24 |
| 学習Dataset Registry | 学習データの登録、内容ハッシュ、Recipe からの解決（未実装・未検証を明記） | [機能説明/学習Dataset%20Registry.md](機能説明/学習Dataset%20Registry.md) | 提案 | 2026-12-24 |
| JSONL の TCP 待ち受け | 旧 Python 版の JSONL サーバを C++ で置き換える設計 | [機能説明/JSONL_TCP待ち受け.md](機能説明/JSONL_TCP待ち受け.md) | 提案 | 2026-12-24 |
| 用途別乱数streamと再現性 | 用途別の乱数streamと並列生成で同じ結果になる条件 | [機能説明/乱数streamと再現性.md](機能説明/乱数streamと再現性.md) | 提案 | 2026-12-24 |
| 候補配置の教師regret | 候補ごとの最良との差（regret）と、複数plannerの合意度の定義 | [機能説明/候補配置の教師regret.md](機能説明/候補配置の教師regret.md) | 提案 | 2026-12-24 |
| AIBackend transport | AIBackend の接続方式（dynamic_library / network / JSONL）の比較と採用案 | [機能説明/AIBackend_transport設計.md](機能説明/AIBackend_transport設計.md) | 提案 | 2026-12-24 |
| C++移行の残作業 | ゲーム本体の C++ 移行で残る作業（57 項目）と優先度 | [機能説明/C++移行の残作業.md](機能説明/C++移行の残作業.md) | 提案 | 2026-12-24 |
| 証明書インシデント棚卸し | Issue #95 の対象パッケージと版の棚卸し | [機能説明/証明書インシデント棚卸し.md](機能説明/証明書インシデント棚卸し.md) | 提案 | 2026-12-24 |
| Issue優先度整理 | 未クローズ Issue の優先度（P0〜P2）と依存関係の整理 | [機能説明/Issue優先度整理.md](機能説明/Issue優先度整理.md) | 提案 | 2026-12-24 |
| 配布物の署名と Attestation | Issue #96 の対応（Windows zip と SHA256SUMS の attestation） | [release-attestation.md](release-attestation.md) | 実装中 | 2026-12-24 |

## 判断記録

- [ADR-0001: 権威的コアはC++20を継続する](decisions/0001-cpp20-authoritative-core.md)（2026-12-19）
- [ADR-0002: ゲームはC++で実装し、Pythonは AI ツールに限る。GUI は SDL2](decisions/0002-cpp-game-python-tooling-sdl2-gui.md)（2026-12-19）

## 英語版（任意）

対象外です。
