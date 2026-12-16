# UX → ドメイン → 業務仕様のサンプル

題材は Cc のタスク受け入れ。実サービスとは接続しない独立したサンプルで、
UX の「勝ち」からドメイン定義と業務仕様までを読み通せる。

## 読む順序

1. [プロダクト UX](spec/ux/product.md): 依頼者が何に困り、何を勝ちとするか。
2. [コアドメイン UX](spec/ux/task-completion.md): その勝ちに完了判断がどう貢献するか。
3. [ドメイン定義](spec/domains/task-completion.domain.json) / [業務仕様](spec/feature/task-completion.md): 責務と不変条件。

Anatomia / Praeforma が参照する UX は同じファイル。書式は [FORMAT_UX.md](../../FORMAT_UX.md)、
consumer の契約は [共通参照仕様](../../protocol/core-domain-ux-consumers.md)。
ここにあるのは資料で、両サービスの自動読取を有効にするものではない。

## 含まないもの

契約・業務実装・観測・受け入れ判定の実行サンプルとそのテストは Node.js 製だったので、2026-12-16 に削除した。
ドメイン定義の `membership` と業務仕様が挙げる `policy.json` は、その実行サンプルのファイルを指しており、
このサンプルには対応するファイルが無い。書式の例として読む。
