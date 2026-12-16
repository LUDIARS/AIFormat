---
type: test
title: AIFormat のテストの概要
service: aiformat
---

# AIFormat のテストの概要

AIFormat はサービスを起動しないので、テストは Node.js 標準のテストランナーによるユニットテストだけを持つ。
統合テストと E2E は対象が無い。

## 種別と対象

| 種別 | 対象 | ファイル数 | 担保するもの |
|---|---|---|---|
| ユニット | `cpp/rules/` の規則表 | 1 | 各規則が規約どおりに検出し、抑制と設定の検証が働くこと |
| ユニット | `cpp/LudiarsCxxBaseline.cmake` | 1 | baseline を取り込んだ target に警告・hardening のフラグが付くこと (cmake が無ければ skip) |
| ユニット | `scripts/leak-checker/` と leak checker のコマンド | 10 | 登録語と 4 種別の検出、除外、報告に値を載せないこと |
| ユニット | `scripts/repository-reset/` | 5 | manifest の入力契約、履歴 bundle、GitHub 操作の順序、公開引き継ぎ ([台帳と所見](./repository-reset-validation.md)) |
| ユニット | `scripts/check-spec-structure.mjs` | 1 | 標準フォルダの欠落が warning に留まり、`.gitignore` の罠だけが失敗になること |
| ユニット | `examples/core-domain-task/` | 3 | 参照サンプルの契約と振る舞い |

テストは本番の GitHub と外部サービスへ接続しない。ローカルの git と代替の adapter を使う。

## ローカルでの実行

```bash
node --test $(git ls-files '*.test.mjs')
node scripts/harness-check.mjs .
```

## 現状

- GitHub Actions のワークフローは `harness-check` だけを実行し、テストは実行しない。
- `.augur/tests.jsonl` に登録しているのは `scripts/repository-reset/` の 5 件と `diff-check` の 6 件で、ほかのテストは登録していない。
- `check-migrations` / `check-personal-data` / `check-latest-json` と `sync.sh` / `sync-local.sh` にはテストが無い。

## やること

- 登録していないテストを Augur の台帳に登録するか、実行する場所を決める。
- `sync-local.sh` の冪等と削除の振る舞いをテストにする。
