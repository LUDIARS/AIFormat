---
type: feature
title: 決定的チェック (harness-check)
service: aiformat
domain: harness-checks
---

# 決定的チェック (harness-check)

## 目的

判断を挟まずに決められるルール違反を、記憶やレビューではなく機械で落とす
([`HARNESS.md`](../../HARNESS.md)「強制できるものは記憶に頼らない」)。使うのは、変更を統合する前の作業者とレビュー担当。

## 振る舞い

`scripts/harness-check.mjs` が 4 つのチェックを順に実行し、1 つでも違反があれば exit 1 を返す。

| チェック | 落とすもの |
|---|---|
| `check-migrations` | マイグレーション SQL の `DROP TABLE` / `DROP COLUMN` / 型変更 / 番号の重複 |
| `check-personal-data` | スキーマとマイグレーションの SQL にある個人データの列 |
| `check-spec-structure` | `.gitignore` の `data/` が `spec/data/` を無視している状態。標準フォルダの欠落は warning だけ |
| `check-latest-json` | `review/<日付>/latest.json` のスキーマ違反 |

`scripts/scaffold-spec.mjs` は、新しいリポジトリに `spec/` の雛形を置く。検査の詳細と抑制の方法は
[`scripts/HARNESS_CHECKS.md`](../../scripts/HARNESS_CHECKS.md)、呼び出し方は
[呼び出し契約](../interface/harness-checks.md) に定める。

## 制約と既知の制限

- `check-personal-data` は `*.sql` だけを見る。ORM のスキーマ定義 (TypeScript など) は見ない。
  列名の `name` と `role` は誤検出を避けるため対象にしていない。
- `check-spec-structure` は標準フォルダの欠落で失敗しない。
- `check-latest-json` は成果物が作業ツリーにあるときだけ検査する。成果物はコミットしない
  ([`REVIEW.md`](../../REVIEW.md)「成果物の配置と latest.json」) ので、CI では対象が無くスキップになる。
- [`script_design/`](../../script_design/) にある検査 (仕様ギャップ、CI セキュリティ、シークレット履歴、ライセンス、依存の監査、
  コード衛生) は設計だけで、このリポジトリに実装は無い。
- [`scripts/HARNESS_CHECKS.md`](../../scripts/HARNESS_CHECKS.md) が挙げる PreToolUse フック
  (`.claude/hooks/harness-guard.mjs`) は、このリポジトリに無い。
