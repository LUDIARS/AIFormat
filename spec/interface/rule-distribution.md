---
type: interface
title: ルール・スキルの配布 (sync) の契約
service: aiformat
domain: rule-distribution
---

# ルール・スキルの配布 (sync) の契約

`sync.sh` / `sync-local.sh` と、同期を受けるプロジェクトとの境界を定める。
同期はローカルのファイル操作だけで、ネットワークと認証を使わない。

## 入力

| 入力 | 内容 |
|---|---|
| `sync.sh [path...]` | 引数があればそのパスを対象にする。無ければ、AIFormat と同じ階層で `CLAUDE.md` に `<!-- BEGIN AIFormat -->` を持つディレクトリを対象にする |
| `sync-local.sh [path]` | 1 プロジェクトを対象にする。引数が無ければカレントディレクトリ |
| `AIFORMAT_CPP` | `1` は C++ ルールを加える。`0` は加えない。未指定なら 3 階層以内の `CMakeLists.txt` の有無で決める (`node_modules` と `.git` は見ない) |

AIFormat 自身を対象に指定したときは何もしない。

## 同期が所有するもの

同期は次の 3 つだけを書き換える。対象プロジェクトの側で編集しても、次の同期で上書きされる。

| 対象 | 内容 |
|---|---|
| `.claude/skills/aiformat-<name>/` | AIFormat の `.claude/skills/aiformat-<name>/` の写し。AIFormat から無くなったものは削除する。旧形式の `.claude/skills/aiformat-<name>.md` も削除する |
| `.claude/commands/aiformat-<name>.md` | AIFormat の `.claude/commands/<name>.md` の写し。AIFormat から無くなったものは削除する |
| `CLAUDE.md` の `<!-- BEGIN AIFormat -->` 〜 `<!-- END AIFormat -->` の区間 | AIFormat 直下の `RULE*.md` の全文。C++ を使う対象には `cpp/RULE_CODE_CPP.md` を加える。区間はファイルの末尾に置く |

## 同期が触らないもの

- `aiformat-` で始まらないスキルとコマンド。
- `CLAUDE.md` の区間の外の本文。ただし末尾の空行は詰める。
- 上の 3 つ以外のファイル。`FORMAT_*.md`、`HARNESS.md`、`REVIEW*.md`、`protocol/`、`cpp/` のツール設定は配らない。
  必要なプロジェクトは AIFormat を直接参照する。`cpp/` のツール設定の同期は
  [`cpp/README.md`](../../cpp/README.md) が定める。

## 受け側の約束

- プロジェクト固有のスキルとコマンドに `aiformat-` で始まる名前を付けない。
- `CLAUDE.md` に `<!-- BEGIN AIFormat -->` と `<!-- END AIFormat -->` を手で書かない。

## 性質

- 同じ入力で繰り返し実行しても結果は変わらない (冪等)。
- バックアップは作らない。対象は git の作業ツリーで、同期の前後を差分で確かめる前提に立つ。
- コミットと push はしない。
