---
type: data
title: AIFormat が扱うデータ
service: aiformat
---

# AIFormat が扱うデータ

[`RULE_DATA_SCHEMA.md`](../../RULE_DATA_SCHEMA.md) に従い、AIFormat が扱うデータの種類・保存先・保護の要否を記す。

AIFormat は DB を持たず、マイグレーションも無い。個人データ (氏名・メール・ロール・認証トークン) は扱わない。
データはすべてファイルで、追跡するものは git、追跡しないものは実行した人の端末に置く。

## 追跡するデータ (公開)

| データ | 種類 | 権威ソース | 保存先 | 保護要否 |
|---|---|---|---|---|
| ルール・フォーマット・レビューテンプレートの本文 (`*.md`) | master | AIFormat | git | 保護不要 (公開) |
| `scripts/scores-keys.json` (`latest.json` の `scores` キー) | master | AIFormat | git | 保護不要 |
| `cpp/` のツール設定と `cpp/rules/` の規則表 | master | AIFormat。`cpp/rules/lib/` の字句処理と拡張子表は Revisor が権威で、ここにあるのは同期コピー | git | 保護不要 |
| `spec/domains/*.domain.json` (ドメイン定義) | master | AIFormat | git | 保護不要 |
| `.anatomia/layers.json` (層の宣言) | master | AIFormat | git | 保護不要 |
| `.augur/tests.jsonl` / `.augur/tests.config.json` (テストの登録台帳) | master | AIFormat | git | 保護不要 |
| `scripts/env-leak-keywords.json` (登録語の空のテンプレート) | master | AIFormat | git | 保護不要。語を書き込まない |
| `scripts/github-repository-reset.example.json` (manifest の例) | master | AIFormat | git | 保護不要。実在の名前を書き込まない |

公開リポジトリなので、追跡するファイルには非公開の案件名・人名・ホスト名・絶対パスを書かない。
これは [leak checker](../feature/leak-checker.md) で確かめる。手順は [ローカル検証](../setup/local-verification.md)「公開面の確認」。

## 追跡しないデータ (端末内)

| データ | 種類 | 権威ソース | 保存先 | 保護要否 | 保護方法 |
|---|---|---|---|---|---|
| `scripts/env-leak-keywords.local.json` (登録語、ワークスペースの絶対パス) | user | 監査する人 | ローカルのファイル | 必要 (非公開の語彙) | `.gitignore` で追跡から外す。報告には語の ID だけを出し、値を出さない |
| leak checker の報告 | user | 監査する人 | ローカルのファイル (リポジトリの外) | 必要 (公開面の検出位置) | 公開リポジトリと CI のログに置かない |
| 履歴移行の manifest・state・bundle・語ファイル・監査結果・handoff | user | 移行を実施する人 | ローカルのファイル (対象リポジトリと公開用 checkout の外) | 必要 | 語・本文・認証情報をログと共有資料に出さない ([履歴移行の引き継ぎ](../feature/repository-reset-handoff.md) AF-RH-02) |
| レビュー成果物 (`review/<日付>/`、`latest.json`) | user | レビューを実施した人 | 各リポジトリの作業ツリー | 必要 | `.gitignore` に `/review/` を入れ、コミットしない |

実行時に同期やキャッシュで複製するデータは無い。追跡するファイルのうち、ほかの正本の写しは次の 2 つで、直すときは写しの元を直す。

| 写し | 写しの元 |
|---|---|
| `tools/.clang-format`、`tools/.clang-tidy` | `cpp/` の同名のファイル。1 行目の `# synced-from` が同期元のコミットを指す |
| `cpp/rules/lib/` の字句処理と拡張子表 | Revisor ([`cpp/README.md`](../../cpp/README.md)) |
