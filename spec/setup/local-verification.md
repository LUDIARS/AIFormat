---
type: setup
title: AIFormat のローカル検証
service: aiformat
domain: harness-checks
---

# AIFormat のローカル検証

AIFormat はサービスを起動しない。検証は Node.js のスクリプトとテストを手元で実行する。

## 前提

- Node.js。版は [`RULE_TECH_STACK.md`](../../RULE_TECH_STACK.md) に従う。
  依存パッケージは無い (`package.json` を持たず、`npm install` は不要)。
- git。
- `cpp/LudiarsCxxBaseline.test.mjs` は cmake と g++ / clang++ を使う。cmake が無ければ skip する。
- 環境変数とシークレットは不要。`scripts/repo-status.mjs` と `scripts/ludiars-pr.mjs` を使うときだけ、
  ワークスペースの場所を引数か `LUDIARS_BASE` で渡す。

## 決定的チェック

```bash
node scripts/harness-check.mjs .
```

`spec/` の構造、マイグレーション、個人データ列、`review/` の `latest.json` を検査する。
違反があれば exit 1。内容は [`scripts/HARNESS_CHECKS.md`](../../scripts/HARNESS_CHECKS.md)。

## テスト

```bash
node --test $(git ls-files '*.test.mjs')
```

ディレクトリを渡すと失敗するので、ファイルを列挙して渡す。種別と現状は
[テストの概要](../test/test-overview.md) を参照する。

## 配布の確認

`sync.sh` と `sync-local.sh` を変えたら、空のディレクトリと導入済みのディレクトリを用意して実行し、
2 回目の実行で `CLAUDE.md` が変わらないこと (冪等) を確かめる。手順は
[配布の導入と更新](./rule-distribution.md)。
