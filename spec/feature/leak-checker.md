---
type: feature
title: 公開リポジトリへの機密流出の監査 (leak checker)
service: aiformat
domain: leak-checker
---

# 公開リポジトリへの機密流出の監査 (leak checker)

## 目的

公開リポジトリに、非公開の案件名・人名・ホスト名・社内アドレス・PC の絶対パスが残っていないかを確かめる。
使うのは、リポジトリを公開する前と公開した後に監査する人。

## 振る舞い

| コマンド | 入力 | 出力 |
|---|---|---|
| `aiformat-leak-scan scan <repo>` | ローカルのリポジトリ 1 つ、またはワークスペース。登録語の設定ファイル | 検出した種別・語の ID・ファイル・行。検出があれば exit 1 |
| `aiformat-public-leak-audit` | `gh` で取得した organization の公開状態と、ローカルにあるリポジトリ | 公開リポジトリの検出だけを載せた報告。取得や走査に失敗して監査が不完全なら exit 2 |
| `aiformat-public-history-audit` | ローカルにあるリポジトリの remote ref から辿れるコミットメッセージ | 同じ登録語による検出。リポジトリは clone しない |

- 登録語のほかに、ホストを特定する 4 種別 (`private-ip` / `local-path` / `machine-name` / `site-name`) を検査する。
  種別ごとに `advisory` / `enforce` / `off` を選べる。
- 報告には語の値と一致した行の本文を載せない。載せるのは語の ID と位置だけ。
- 非公開リポジトリの名前は実行時に導き、ハッシュのラベルに置き換える。

実装は C++ で、[`tools/`](../../tools/README.md) をビルドして使う。使い方の正本は [`scripts/LEAK_CHECKER.md`](../../scripts/LEAK_CHECKER.md)。

## データ

登録語の設定は機微な情報を含むので、追跡しないローカルのファイルに置く
([データスキーマ](../data/data-schema.md))。

## 制約と既知の制限

- `aiformat-leak-scan` と `aiformat-public-leak-audit` は、git の履歴、Issue、PR、Release、Wiki を走査しない。
- `aiformat-leak-scan` は、登録語が 1 件も無いと何も走査せずに exit 0 で終わる。ホストを特定する 4 種別も検査しない。
  追跡している空のテンプレート (`scripts/env-leak-keywords.json`) を渡した走査は、検査したことにならない。
- `aiformat-leak-scan` の browser の GUI (`serve`、`--port`) は C++ 版に無い。指定すると exit 2 で終わる。
- 公開リポジトリのうちローカルに無いものは、取得せずに skip として報告する。
- ホスト種別の規則は Revisor にも同じものがあり、片方だけを変えると判定がずれる。
- 履歴全体のシークレット走査は [`script_design/SECRET_HISTORY.md`](../../script_design/SECRET_HISTORY.md) の設計だけで、実装は無い。
