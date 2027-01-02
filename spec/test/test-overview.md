---
type: test
title: AIFormat のテストの概要
service: aiformat
domain: repository-meta
---

# AIFormat のテストの概要

AIFormat はサービスを起動しないので、テストはユニットテストだけを持つ。統合テストと E2E は対象が無い。
C++ の道具は GoogleTest と CTest、Node.js で残しているものは Node.js 標準のテストランナーで実行する。

## 種別と対象

| 実行 | 対象 | 置き場所 | 担保するもの |
|---|---|---|---|
| CTest | 共通ライブラリ `aiformat_common` | `tools/tests/common/` | プロセス実行、JSON、ファイル入出力、文字列処理、引数の解釈が、失敗を `Expected` で返すこと |
| CTest | leak checker のライブラリ `aiformat_leak` | `tools/tests/leak/` | 登録語と 4 種別の検出、除外、報告に値を載せないこと |
| CTest | leak checker のアプリ 3 本 | `tools/tests/apps_leak_scan/` など | 引数、終了コード、レポートの形 |
| CTest | `aiformat-repo-status`、`aiformat-utf8bom` | `tools/tests/apps_repo_status/`、`tools/tests/apps_utf8bom/` | 引数、終了コード、対象外のファイルを書き換えないこと |
| CTest | `cpp/LudiarsCxxBaseline.cmake` | `tools/tests/cxx_baseline/` | baseline を取り込んだ target に警告と hardening のフラグが付くこと |
| Node.js | `cpp/rules/` の規則表 | `cpp/rules/` | 各規則が規約どおりに検出し、抑制と設定の検証が働くこと |
| Node.js | `scripts/repository-reset/` | `scripts/repository-reset/` | manifest の入力契約、履歴 bundle、GitHub 操作の順序、公開引き継ぎ ([台帳と所見](./repository-reset-validation.md)) |
| Node.js | `examples/screen/` の MONAD の画面 | `examples/screen/` | 見本の宣言に直す所が無いこと、誤った宣言を場所つきで断ること、JSON Schema と検査が食い違わないこと、必須パーツの知らせ、値の印と条件の読み方。画面は開かない |
| Node.js | `examples/monad/` の画面の無い MONAD | `examples/monad/` | 見本の宣言に直す所が無いこと、変数 1 つだけの実体、どの MONAD にも属さない操作、答えの形と違う状態や key、移り方の無い状態を、名指しで断ること |

テストは本番の GitHub と外部サービスへ接続しない。ローカルの git と代替の実行関数を使う。

## ローカルでの実行

手順は [ローカル検証](../setup/local-verification.md) にある。

## 現状

- GitHub Actions はテストを実行しない。
- [Augur の登録一覧](../../.augur/tests.jsonl) は計 6 件。うち 5 件は `scripts/repository-reset/` の Node.js テスト、
  1 件は `diff-check` (`git diff --check`)。後者は作業ツリーとインデックスの差分で空白の誤りや競合マーカーを検出する。
  ステージ済みの差分を調べる場合は別途 `git diff --cached --check` を使う。
- CTest と `cpp/rules/` のテストはこの登録に含まれない。登録の有無と実行結果を区別する。
- 共通規約の参照は[移行手順](../setup/rule-distribution.md) に沿って各環境で手動確認する。
- `tools/` の Windows 用のソースは、Windows でビルドも実行もしていない。
- 整形と clang-tidy は LLVM 18 で確かめており、規約が固定する 19 では確かめていない。

## やること

- C++ のテストを Revisor に登録する ([`RULE_CODE_CPP.md`](../../cpp/RULE_CODE_CPP.md) §C3.4)。
- `tools/` を Windows (MSVC) でビルドしてテストする。
