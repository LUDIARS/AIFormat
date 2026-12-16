---
type: feature
title: C++ コード規約とツール設定の正本
service: aiformat
domain: cpp-coding-rules
---

# C++ コード規約とツール設定の正本

## 目的

LUDIARS の C++ リポジトリが、同じ規約と同じ検査設定を使えるようにする。使うのは、C++ リポジトリの開発者と、
そこで作業する AI エージェント、レビュー担当。

## 提供するもの

| 提供物 | 内容 |
|---|---|
| [`cpp/RULE_CODE_CPP.md`](../../cpp/RULE_CODE_CPP.md) | C++ の規約本文。各規約に担保の手段を書く |
| `cpp/.clang-format` / `.clang-tidy` / `.editorconfig` | 整形・静的解析・エディタ設定 |
| `cpp/LudiarsCxxBaseline.cmake` | 警告・hardening・configure 検査の baseline |
| `cpp/rules/` | 正規表現の規則表と CLI (`node cpp/rules/cpp-rules.mjs <repo> --base <merge-base>`) |

各リポジトリは、ここから版を付けてコピーした同期コピーを使う。コピーの手順と上書きの決まりは
[`cpp/README.md`](../../cpp/README.md) に定める。

規約本文は、C++ を使うプロジェクトの `CLAUDE.md` に [sync](./rule-distribution.md) が埋め込む。
ツール設定は sync では配らず、`cpp/README.md` の手順でコピーする。

## 制約と既知の制限

- clang-format と clang-tidy は LLVM 19 に固定する。18 以前では一部の check が黙って無効になる。
- 規則表を編集時に適用するフックと、Revisor の登録テスト (`cpp-format` / `cpp-tidy` / `cpp-build-policy`) は
  AIFormat の外にある。このリポジトリが持つのは規則表と設定の正本、そのテストまで。
- 規約本文が「未実装の担保」として挙げる検査 (`scripts/check-rule-ids.mjs` など) は、このリポジトリに無い。
