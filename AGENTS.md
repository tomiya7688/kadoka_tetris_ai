# 開発エージェント向けルール

このファイルは必要資料へのリンクだけを置く。ルールの本文は各リンク先が正本で、ここへ重複して書かない。

- 作業開始・探索・検証順序: [AI_CONTEXT.md](AI_CONTEXT.md)、[docs/context-routing.md](docs/context-routing.md)、[docs/ワークフロー/ワークフロー.md](docs/ワークフロー/ワークフロー.md)
- 開発予定・評価フィードバック: [docs/開発予定.md](docs/開発予定.md)、[docs/評価/評価者からのフィードバック.md](docs/評価/評価者からのフィードバック.md)
- 責務境界・AI提案・ツモ制約: [docs/AI用チートシート.md](docs/AI用チートシート.md)、[docs/cpp-core-migration.md](docs/cpp-core-migration.md)、[docs/decisions/0001-cpp20-authoritative-core.md](docs/decisions/0001-cpp20-authoritative-core.md)
- 兄弟プロジェクトの方式確認: [docs/sibling-project-alignment.md](docs/sibling-project-alignment.md)
- 設計書・図表: [docs/設計書.md](docs/設計書.md)、[docs/README.md](docs/README.md)、[.claude/cloud-rules/DESIGN_DOCS_RULES.md](.claude/cloud-rules/DESIGN_DOCS_RULES.md)
- コーディング・レビュー基準: [docs/コーディング規約.md](docs/コーディング規約.md)、[docs/レビュー基準.md](docs/レビュー基準.md)
- 実装手順・配布ビルド・整形: [docs/実装手順.md](docs/実装手順.md)、[docs/formatting.md](docs/formatting.md)
- 比較条件（seed・bounded runtime）: [docs/CPUベンチマーク.md](docs/CPUベンチマーク.md)
- サブエージェント運用・Claude共通ルール: [CLAUDE.md](CLAUDE.md)、[.claude/cloud-rules/DELEGATION_RULES.md](.claude/cloud-rules/DELEGATION_RULES.md)

## 資料に未記載のルール（移動先が決まるまでここに残す）

- Git: 公開先不明なら推測でリポジトリを作らない。無関係なファイルをコミットしない。強制pushや既存変更の破棄はしない。
- 継承設計の共通規約（必須）:
  - 具象クラス A を継承するクラス B を、さらにクラス C が継承することを禁止する（`具象A → B → C`。B が抽象クラスでも禁止）。`抽象A → 具象B → C` は該当しない。
  - 具体的な処理を持つクラスの継承は原則避ける。単なる実装再利用なら委譲・合成を優先する。
  - 継承は、共通の形・契約が既にあるか、同じ形の型が今後必要と合理的に予測できる場合に限って検討する。推測だけで階層を作らない。
  - 禁止規則に違反しなくても、階層が読みづらい・責務が曖昧・置換できないならレビューで不合格とする。
  - `Object` 等の暗黙の最上位型とインターフェースの実装は判定に含めない。より厳しい既存規約を優先し、設計正本で明示した特例は維持する。新規・変更コードに適用し、無関係な旧コードは一括改修しない。
- サブエージェント: 同じファイルを複数のエージェントに同時に編集させない。返ってきた結果は、重要な点だけ主担当が原典で確認する。
