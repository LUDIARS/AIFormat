---
type: setup
title: AIFormat のローカル検証
service: aiformat
domain: repository-meta
---

# AIFormat のローカル検証

AIFormat はサービスを起動しない。検証は、C++ の道具のビルドとテスト、Node.js で残している
テストを手元で実行する。

## 前提

| もの | 用途 |
|---|---|
| CMake 3.24 以上、Ninja、C++20 のコンパイラ | `tools/` のビルド |
| nlohmann_json、OpenSSL 3、GoogleTest | `tools/` の依存。ホストのパッケージを `find_package` で探す |
| git | テストが一時リポジトリを作る |
| Node.js | `cpp/rules/` の規則表と、履歴移行ツール (`scripts/repository-reset/`) だけが使う。依存パッケージは無い |

版と Ubuntu でのパッケージ名は [`tools/README.md`](../../tools/README.md) を参照する。
Node.js の版は [`RULE_TECH_STACK.md`](../../RULE_TECH_STACK.md) に従う。環境変数とシークレットは不要。

## C++ の道具のビルドとテスト

`tools/` で実行する。

```bash
cmake --preset ninja-dev
cmake --build --preset ninja-dev
ctest --preset ninja-dev
```

提出の前に、警告をエラーにする `verify` と、サニタイザを付ける `asan-ubsan` でも同じ 3 つを実行する。
preset の内容は [`tools/README.md`](../../tools/README.md) にある。

## C++ 規約の検査

リポジトリのルートで実行する。新しいファイルは `git add -N` してから渡す。

```bash
node cpp/rules/cpp-rules.mjs . --base origin/main
```

## Node.js で残しているテスト

```bash
node --test $(git ls-files '*.test.mjs')
```

ディレクトリを渡すと失敗するので、ファイルを列挙して渡す。種別と現状は
[テストの概要](../test/test-overview.md) を参照する。

## 公開面の確認

追跡するファイルに非公開の名前と端末固有のパスが残っていないかを、提出の前に確かめる。
登録語のファイルは追跡しないローカルのファイルに置く ([`scripts/LEAK_CHECKER.md`](../../scripts/LEAK_CHECKER.md))。

```bash
tools/build/ninja-dev/apps/leak-scan/aiformat-leak-scan scan . --config scripts/env-leak-keywords.local.json
```

登録語が 1 件も無いと、何も走査せずに exit 0 で終わる。`local-path` などホストを特定する種別は既定で `advisory` で、
検出があっても exit 0 のままなので、一覧を読んで確かめる。雛形の例 (`C:\path\to\repo` など) も検出に出る。

## 配布の確認

`sync.sh` と `sync-local.sh` を変えたら、空のディレクトリと導入済みのディレクトリを用意して実行し、
2 回目の実行で `CLAUDE.md` が変わらないこと (冪等) を確かめる。手順は
[配布の導入と更新](./rule-distribution.md)。

## 機械で確かめていないもの

`spec/` の構造、個人データ列、マイグレーション、`latest.json` の形を検査していたスクリプトは
2026-12-16 に廃止した。これらはレビューで確かめる。
