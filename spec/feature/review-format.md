---
type: feature
title: レビューフォーマットと実行プロンプト
service: aiformat
domain: review-format
---

# レビューフォーマットと実行プロンプト

## 目的

どのリポジトリのレビューでも、同じ観点・同じ評価の決め方・同じ出力の形を使えるようにする。
使うのは、レビューを実施する AI エージェントと、結果を読む人。

## 提供するもの

| 提供物 | 内容 |
|---|---|
| [`REVIEW.md`](../../REVIEW.md) | スタイルの判定、手順、評価の決定ルール、成果物の配置、AUTOFIX の範囲 |
| `common/` | どのスタイルにも使う観点のテンプレート |
| `web/` / `local-app/` / `game/` | スタイルごとの総合評価表と固有の観点 |
| [`prompt/`](../../prompt/README.md) | フルレビュー、PR 差分レビュー、仕様欠落の検知の実行プロンプト |
| `scripts/scores-keys.json` | `latest.json` の `scores` キーの正本 |

## 振る舞い

1. 対象リポジトリのスタイルを判定し、使うテンプレートを決める。
2. テンプレートを `review/<日付>/` へコピーして記入し、評価を重大度から導く。
3. 総合評価表と `latest.json` を同じディレクトリに出す。`latest.json` は
   [`check-latest-json`](./harness-checks.md) が検査する。

## 制約と既知の制限

- 成果物はリポジトリに上げない。`review/` は `.gitignore` に入れる。
- 前回レビューとの突合は、作業ツリーに前回の成果物が残っているときだけできる。
- 観点を増減したら、総合評価表と `scripts/scores-keys.json` を同時に更新し、`format_version` を上げる。
