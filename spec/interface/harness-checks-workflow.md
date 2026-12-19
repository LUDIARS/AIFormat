---
type: interface
title: 再利用ワークフロー harness-checks の呼び出し契約 (跡地)
service: aiformat
domain: repository-meta
---

# 再利用ワークフロー harness-checks の呼び出し契約 (跡地)

他のリポジトリが `workflow_call` で呼ぶ [`.github/workflows/harness-checks.yml`](../../.github/workflows/harness-checks.yml) の境界を定める。
ここで実行していた決定的チェックは 2026-12-16 に廃止した。ワークフローは、呼び出し元を失敗させないためだけに残している。

## 旧呼び出しの識別例

既存の呼び出し元を調べるための例。新しい workflow には追加しない。

```yaml
jobs:
  harness:
    uses: LUDIARS/AIFormat/.github/workflows/harness-checks.yml@main
```

| 項目 | 内容 |
|---|---|
| secret `aiformat_token` | 任意。受け取るだけで使わない (以前の呼び出し方を壊さないため) |
| 入力 | 無い |
| 権限 | `permissions: {}`。呼び出し元のリポジトリを checkout しない |
| 動作 | 廃止を知らせる 1 行を出す job が 1 つあるだけ。何も検査しない |
| 結果 | 案内が正常に出れば成功する。呼び出し元の検査結果を示さない |

## 互換性

- job の名前 (`harness`) と secret の名前は変えない。呼び出し元の required check と secret の指定がこれに依存する。
- 検査を足さない。検査は各リポジトリのローカル検証と Revisor の登録テストで行う
  ([`RULE_TEST.md`](../../RULE_TEST.md) §1)。

## 未決

- [`RULE.md`](../../RULE.md) §6.5 は GitHub Actions の workflow を置かないと定める。このファイルはそれと食い違ったまま残っている。
  呼び出し元の workflow を外し終えたら削除する。
- 呼び出し元がどのリポジトリに残っているかは、このリポジトリからは確かめていない。削除の前に、
  organization の各リポジトリの `.github/workflows/` を `harness-checks.yml` で検索して確かめる。
