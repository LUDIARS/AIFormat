# protocol/ — サービス間のプロトコル

複数の LUDIARS サービスが同じ意味で読み書きする契約の正本を置く。
1 つのサービスだけが所有する API は、そのサービスのリポジトリの `spec/interface/` に書く。
ここに置くのは、当事者が 2 つ以上あり、片方のリポジトリに置くともう片方が正本を持てない契約である。

## 文書

| 文書 | 当事者 | 内容 | 状態 |
|---|---|---|---|
| [`service-transport.md`](./service-transport.md) | 契約をサービス間で運ぶすべてのサービス | サービス間の要求と応答を運ぶ土台。TCP + TLS 1.3 の相互認証、バイナリのフレーム、要求ごとの資格情報、operation と error の番号の割り当て、Cernere との常時セッション | planned |
| [`ux-reference-read-contract.md`](./ux-reference-read-contract.md) | Anatomia (提供)、Praeforma とその他の consumer (利用) | UX 正本の参照読取と版別承認。識別子、状態、診断、cache、認証、互換規則 | planned |
| [`core-domain-ux-consumers.md`](./core-domain-ux-consumers.md) | Anatomia、Praeforma | UX 正本を読む consumer が満たす受け入れ条件 | planned |
| [`praeforma-save-format.md`](./praeforma-save-format.md) | Praeforma、UX 正本を持つ各リポジトリ | OKF Markdown と構造化 JSON を分ける保存形式 | planned |
| [`ux-value-dialogue.md`](./ux-value-dialogue.md) | Praeforma などの対話を行うサービス、Anatomia | UX 価値の不足と矛盾を対話で解決する契約 | planned |

`planned` は設計の合意であり、当事者のサービスに実装があることを示さない。

サービス間 (server と server) の要求と応答は HTTP に載せず、`service-transport.md` で運ぶ。
browser や mobile に面する経路は対象外である。

## 関連する正本

- UX 文書の書式: [`FORMAT_UX.md`](../FORMAT_UX.md)
- 認証と token の形: [`FORMAT_AUTH.md`](../FORMAT_AUTH.md)
- 認証・通信の基盤ルール: [`RULE.md`](../RULE.md) §1

## 決まり

- 契約を変えるときは、互換規則をその契約の本文に従って判定する。互換でない変更は、当事者のサービスの対応と合わせて計画する。
- 当事者のサービスは、自分のリポジトリに契約の写しを持たず、この文書を参照する。
- ここの文書は [sync](../spec/interface/rule-distribution.md) では配らない。
- 契約を足すときは、上の表に当事者と状態を登録する。
- 契約は応答の意味を `code` で定め、HTTP の status に意味を持たせない。
