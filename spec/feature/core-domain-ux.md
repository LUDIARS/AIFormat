---
title: コアドメイン UX 定義と契約受け入れサンプル
type: feature
service: aiformat
domain: core-domain-ux
status: implemented
---

# コアドメイン UX 定義と契約受け入れサンプル

neco の 2026-09-07 指示: コアドメインには独立した UX 定義書を作り、Anatomia と
Praeforma が同じ資料を参照する。資料は「プロダクトが何を解決するか / 何を勝ちとするか」を記載する。

書式の正本は [FORMAT_UX.md](../../FORMAT_UX.md)。個別内容の正本は対象プロダクトの
`spec/ux/`。ドメイン定義・画面仕様・実装計画と別の責務として維持する。
読み取り側の契約は [共通参照仕様](../../protocol/core-domain-ux-consumers.md)。

参照サンプルは [examples/core-domain-task](../../examples/core-domain-task/README.md)。
タスク完了の UX → ドメイン定義 → 業務仕様 (不変条件) を文書で示す。
契約・観測・受け入れ判定の実行サンプルは Node.js 製だったので、2026-12-16 に削除した。
サンプルの人工的な承認は実プロダクトの承認には使えない。

## 受け入れ条件

- 書式は対象利用者・問題・プロダクトの勝ち・コアドメインの貢献・制約を別々に記載できる。
- Anatomia/Praeforma は同じ文書 ID / リポジトリ / パス / 内容ハッシュで文書を参照する。
- 実行しなかった検証は成功として報告しない。
