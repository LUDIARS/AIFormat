# knowledge/ — 蓄積型ナレッジの索引

AIFormat で発生した事実の記録を置く ([`FORMAT_SPEC.md`](../../FORMAT_SPEC.md) §8)。
作業の始めには読まず、必要になったときに引く。記録を足したら、下の 2 つの表に登録する。

## 新着一覧

| 日付 | 記録 | 要約 |
|---|---|---|
| 2026-09-07 | [残作業タスクの末尾空行で差分チェックが失敗](./problems/2026-09-07-residual-task-eof-whitespace.md) | task 文書の末尾の空行で `diff-check` が落ち、Revisor の審査で止まった |
| 2026-07-28 | [Public repository retained local identity and workspace paths](./problems/2026-07-28-public-repository-local-identity-and-reset.md) | 公開リポジトリの履歴に端末のアカウント名と絶対パスが残り、履歴を打ち直した |
| 2026-07-27 | [Public repositories lacked a private-reference audit](./problems/2026-07-27-public-private-reference-audit-gap.md) | 公開リポジトリに非公開の名前が残っていないかを確かめる手段が無かった |

## タグ索引

| タグ | 記録 |
|---|---|
| `confidentiality` | [2026-07-27](./problems/2026-07-27-public-private-reference-audit-gap.md)、[2026-07-28](./problems/2026-07-28-public-repository-local-identity-and-reset.md) |
| `diff-check` | [2026-09-07](./problems/2026-09-07-residual-task-eof-whitespace.md) |
| `history` | [2026-07-28](./problems/2026-07-28-public-repository-local-identity-and-reset.md) |
| `leak-checker` | [2026-07-27](./problems/2026-07-27-public-private-reference-audit-gap.md) |
| `public-repository` | [2026-07-27](./problems/2026-07-27-public-private-reference-audit-gap.md)、[2026-07-28](./problems/2026-07-28-public-repository-local-identity-and-reset.md) |
| `repository-reset` | [2026-07-28](./problems/2026-07-28-public-repository-local-identity-and-reset.md) |
| `revisor` | [2026-09-07](./problems/2026-09-07-residual-task-eof-whitespace.md) |
| `tasks` | [2026-09-07](./problems/2026-09-07-residual-task-eof-whitespace.md) |

## 書式について

3 件とも `spec/plan/problem_logs/` に書かれていたものを、2026-12-17 にここへ移した。
本文は書かれたときの見出し (Summary / Cause / Fix など) のまま残している。新しく足す記録は、§8 の
「症状・原因・解決策・再発防止」の形で書く。
