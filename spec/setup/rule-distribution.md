---
type: setup
title: ルール・スキルの配布 (sync) の導入と更新
service: aiformat
domain: rule-distribution
---

# ルール・スキルの配布 (sync) の導入と更新

AIFormat のルールとスキルを、各プロジェクトの作業ツリーへ写す手順。
何が書き換わるかは [配布の契約](../interface/rule-distribution.md) を参照する。

## 前提

- bash、`awk`、`find` が使えること (Windows は Git Bash か WSL)。
- AIFormat と対象プロジェクトの両方がローカルにあること。ネットワークは使わない。
- 環境変数とシークレットは不要。

## 初回の導入

対象のパスを指定して実行する。`CLAUDE.md` が無ければ作る。

```bash
/path/to/AIFormat/sync.sh /path/to/project
```

対象プロジェクトの中から実行してもよい。

```bash
bash /path/to/AIFormat/sync-local.sh
```

## 更新

AIFormat を更新したら、引数なしで実行する。AIFormat と同じ階層にあるディレクトリのうち、
`CLAUDE.md` に `<!-- BEGIN AIFormat -->` の区間を持つもの (導入済みのプロジェクト) がすべて対象になる。

```bash
/path/to/AIFormat/sync.sh
```

## C++ ルールを加えるかどうか

対象の 3 階層以内に `CMakeLists.txt` があれば、`cpp/RULE_CODE_CPP.md` も埋め込む。
判定を上書きするときは環境変数で指定する。

```bash
AIFORMAT_CPP=1 /path/to/AIFormat/sync.sh /path/to/project   # 加える
AIFORMAT_CPP=0 /path/to/AIFormat/sync.sh /path/to/project   # 加えない
```

## 同期した後

同期は対象の作業ツリーを書き換えるだけで、コミットはしない。差分を確かめてから、
対象プロジェクトの手順でコミットする。
