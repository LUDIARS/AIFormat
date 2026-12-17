---
type: interface
title: 共通規約の参照契約
service: aiformat
domain: rule-distribution
---

# 共通規約の参照契約

- プロジェクトが使う `CLAUDE.md` や `AGENTS.md` に AIFormat の入口と固有の指示を書く。共通本文を複製しない。
- [HARNESS.md](../../HARNESS.md) と [README](../../README.md) から対象の規約・書式・レビュー項目を選び、
  同じコミットの本文を読む。参照した SHA と対象ファイルをレビュー記録に残す。
- リンクを置くだけでは規約やスキルは読み込まれない。必要なスキル・コマンドは対象プロジェクトと適用条件を確認してから参照する。
  読めない正本は未確認として扱い、古いコピーを根拠に適合と判定しない。
- AIFormat から他の作業ツリーや個人環境へ書き込まない。[C++ のツール設定](../../cpp/README.md) の導入は別に扱う。
