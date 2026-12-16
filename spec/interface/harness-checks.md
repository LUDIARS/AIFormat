---
type: interface
title: 決定的チェックの呼び出し契約
service: aiformat
domain: harness-checks
---

# 決定的チェックの呼び出し契約

他のリポジトリが AIFormat の決定的チェックを呼ぶときの境界を定める。
各チェックの検査内容は [`scripts/HARNESS_CHECKS.md`](../../scripts/HARNESS_CHECKS.md) を正本とする。

## コマンド

```text
node <AIFormat>/scripts/harness-check.mjs [repoDir] [--json]
```

| 項目 | 内容 |
|---|---|
| `repoDir` | 検査するリポジトリ。省略するとカレントディレクトリ |
| `--json` | 各チェックへそのまま渡す。各チェックが結果を JSON で出力する |
| exit 0 | 全チェックが通った (warning だけの場合を含む) |
| exit 1 | 1 つ以上のチェックが違反を見つけた |

個別のチェックは `scripts/check-*.mjs` を同じ引数で直接呼べる。

## 対象リポジトリから読むもの

| パス | 読むチェック |
|---|---|
| `migrations/**/*.sql` | `check-migrations` |
| `migrations/` と `spec/data/` の `*.sql` | `check-personal-data` |
| `.harness-allow-personal-data.json` | `check-personal-data` (誤検出の抑制。任意) |
| `spec/` と `.gitignore` | `check-spec-structure` |
| `review/<YYYY-MM-DD>/latest.json` | `check-latest-json` (成果物が作業ツリーにあるときだけ) |

対象リポジトリには書き込まない。ネットワークは使わない。

## 再利用可能ワークフロー

`.github/workflows/harness-checks.yml` は `workflow_call` で呼べる。

```yaml
jobs:
  harness:
    uses: LUDIARS/AIFormat/.github/workflows/harness-checks.yml@main
```

| 項目 | 内容 |
|---|---|
| secret `aiformat_token` | 任意。AIFormat を checkout する token。未指定なら `github.token` |
| 動作 | 呼び出し元と AIFormat の `main` を checkout し、`node .aiformat/scripts/harness-check.mjs .` を実行する |

## 未決

- [`RULE.md`](../../RULE.md) §6.5 と [`RULE_TEST.md`](../../RULE_TEST.md) §1 は GitHub CI の workflow を置かないと定める。
  このワークフローと `.github/workflows/harness.yml` はそれと食い違ったまま残っている。
  ルールを改めるか、ワークフローを外すかは決まっていない。
- ワークフローの Node.js は 20 で、[`RULE_TECH_STACK.md`](../../RULE_TECH_STACK.md) が定める版と一致していない。
