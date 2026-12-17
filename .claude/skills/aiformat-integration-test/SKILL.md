---
name: aiformat-integration-test
description: "Ars プロジェクトの統合テストを実行し、エラーを修正する。Ars の統合テストを頼まれたときに使う。"
---

# 統合テストスキル

Ars 専用。[テスト規約](../../../RULE_TEST.md) と [作業・提出規約](../../../RULE.md) §6 に従う。
Ars 側の構成と検証手順を確認し、下表が適用できる場合にローカルで実行する。

## 起動方法

- `/integration_test` コマンド
- 「統合テスト」と入力

## テスト対象

| セクション | コマンド | 対象 |
|-----------|---------|------|
| Frontend | `cd ars-editor && npm run lint && npx tsc -b && npm run build` | ESLint + TypeScript + Vite ビルド |
| Rust Backend | `cd ars-editor/src-tauri && cargo clippy --features web-server --no-default-features --bin ars-web-server -- -D warnings && cargo test` | Clippy + ユニットテスト |

## 失敗時の対応

1. 実行したコマンドと結果を記録する。実行できなかった項目は未確認とし、理由を残す。
2. 修正を依頼された場合は専用 worktree の fix ブランチで最小限の修正を行い、再検証する。
   テストの削除・スキップは禁止。成功、同一エラー 3 回、修正 15 回のいずれかで終了する。
3. 提出が依頼範囲に含まれ、検証が通った場合は Revisor 経由で提出する。
   Revisor が利用できない場合は差分と検証結果を残し、未提出と報告する。
