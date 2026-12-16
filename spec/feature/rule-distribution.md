---
type: feature
title: ルール・スキルの配布 (sync)
service: aiformat
domain: rule-distribution
---

# ルール・スキルの配布 (sync)

## 目的

各プロジェクトで作業する AI エージェントが、AIFormat を別に開かなくても共通ルールとスキルを読める状態にする。
使うのは、プロジェクトに AIFormat を導入する人と、AIFormat を更新した人。

## 振る舞い

1. `sync.sh` が対象のプロジェクトを決め、1 件ずつ `sync-local.sh` を呼ぶ。
2. `sync-local.sh` が、AIFormat のスキルとコマンドを `aiformat-` の名前で対象へ写す。
   AIFormat から無くなったものは対象からも消す。
3. 直下の `RULE*.md` の全文を、対象の `CLAUDE.md` の AIFormat 区間へ埋め込む。
   C++ を使う対象には `cpp/RULE_CODE_CPP.md` も加える。

書き換える範囲と入力は [配布の契約](../interface/rule-distribution.md)、手順は
[導入と更新](../setup/rule-distribution.md) に定める。

## 制約と既知の制限

- bash が要る。Windows 向けの実装は無い。
- 配るのはルール (`RULE*.md`) とスキル・コマンドだけ。`HARNESS.md`、`FORMAT_*.md`、`REVIEW*.md` は配らない。
- ルールは全文を埋め込むので、対象の `CLAUDE.md` は大きくなる。
- 同期はコミットしない。同期し忘れたプロジェクトには古いルールが残り、それを知らせる仕組みは無い。
- スキルは Claude Code の形式 (`.claude/skills/<name>/SKILL.md`) だけを配る。ほかのエージェントへの配布は扱わない。
