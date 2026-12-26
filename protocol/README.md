# protocol/ — サービス間のプロトコル

複数の LUDIARS サービスが同じ意味で読み書きする契約の正本を置く。
1 つのサービスだけが所有する API は、そのサービスのリポジトリの `spec/interface/` に書く。
ここに置くのは、当事者が 2 つ以上あり、片方のリポジトリに置くともう片方が正本を持てない契約である。

## 文書

| 文書 | 当事者 | 内容 | 状態 |
|---|---|---|---|
| [`service-transport.md`](./service-transport.md) | 契約をサービス間で運ぶすべてのサービス | サービス間の要求と応答を運ぶ土台。同じ PC は共有メモリ、別の PC は WebSocket (wss)。どちらも TLS 1.3 の相互認証で相手を確かめ、一本の接続を両端が使う。バイナリのフレーム、要求ごとの資格情報、`pending` の続きを送る `push`、Cernere との常時セッション。operation と error の番号は本書の「番号の割り当て」 | planned |
| [`stateful-process-chain.md`](./stateful-process-chain.md) | チェーンで答える操作を持つすべてのサービスと、その呼び出し元 | ステートフルプロセスチェーン。仕事を並列で有限階層の木に分け、単位ごとに状態と結果を返す。規定時間を過ぎたら `pending` で答え、続きを push で送る | planned |
| [`chain-carriage.md`](./chain-carriage.md) | 画面や子プロセスとの間でチェーンを運ぶサービス | 封筒を JSON で運ぶ形。HTTPS で始めて WebSocket で続きを受ける、子プロセスが一行ずつ書く | planned |
| [`service-operations.md`](./service-operations.md) | Concordia、機能を提供するサービス | 運営エンジンがサービスの機能を聞き、実行を頼み、状態と結果を読み、取り消す共通の 5 操作。実行はチェーンで答える | planned |
| [`ux-reference-read-contract.md`](./ux-reference-read-contract.md) | Anatomia (提供)、Praeforma とその他の consumer (利用) | UX 正本の参照読取と版別承認。識別子、状態、診断、cache、認証、互換規則 | planned |
| [`core-domain-ux-consumers.md`](./core-domain-ux-consumers.md) | Anatomia、Praeforma | UX 正本を読む consumer が満たす受け入れ条件 | planned |
| [`praeforma-save-format.md`](./praeforma-save-format.md) | Praeforma、UX 正本を持つ各リポジトリ | OKF Markdown と構造化 JSON を分ける保存形式 | planned |
| [`ux-value-dialogue.md`](./ux-value-dialogue.md) | Praeforma などの対話を行うサービス、Anatomia | UX 価値の不足と矛盾を対話で解決する契約 | planned |
| [`common-identifiers.md`](./common-identifiers.md) | 共通基盤を使うサービス | サービスコードと認証タイプの意味、確認済みの値、採用・採番時の登録方法 | 採用済みの値 |

`planned` は設計の合意であり、当事者のサービスに実装があることを示さない。

サービス間 (server と server) の要求と応答は HTTP に載せず、`service-transport.md` で運ぶ。
browser や mobile に面する経路は HTTPS と WebSocket のままとし、チェーンは `chain-carriage.md` の形で運ぶ。

## 番号の割り当て

[`service-transport.md`](./service-transport.md) の `operation` と `code` は、上位 1 byte を契約の番号、
下位 1 byte を契約の中の番号とする。[サービス共通操作契約](service-operations.md)の `Execute` で運ぶ機能には番号を付けず、
機能の名前と版で指す。ほかのサービスから直に呼ぶ操作だけに番号を割り当てる。番号は本節で割り当て、契約の文書は割り当てられた番号と名前を併記する。一度割り当てた番号を、別の意味に使い回さない。
`code` の `0x0000` は使わない。

| 契約の番号 | 契約 |
|---|---|
| `0x00` | [サービス間 transport](service-transport.md) |
| `0x01` | [UX 参照読取契約](ux-reference-read-contract.md) |
| `0x02` | [UX 価値対話契約](ux-value-dialogue.md) |
| `0x03` | [サービス共通操作契約](service-operations.md) |
| `0x04` | [ステートフルプロセスチェーン](stateful-process-chain.md) |
| `0x05` | [サービス間の接続](https://github.com/LUDIARS/Cernere/blob/1569772b7bb345e498bcd314accd598e9a15a19d/spec/interface/service-link.md) (正本は Cernere) |

| `operation` | 名前 |
|---|---|
| `0x0101` | `ux.documents.read` |
| `0x0301` | `Describe` |
| `0x0302` | `Execute` |
| `0x0303` | `GetStatus` |
| `0x0304` | `GetResult` |
| `0x0305` | `Cancel` |
| `0x0306` | 欠番 (`ReportEvent`。2026-12-25 に廃止) |
| `0x0401` | `ReadChain` |
| `0x0402` | `CancelChain` |
| `0x0501` | `service-link.session.open` |
| `0x0502` | `service-link.credential.issue` |
| `0x0503` | `service-link.register.wait` |
| `0x0504` | `service-link.command` |

| `code` | 名前 | `retryable` |
|---|---|---|
| `0x0001` | `TRANSPORT_MALFORMED` | 0 |
| `0x0002` | `TRANSPORT_OPERATION_UNKNOWN` | 0 |
| `0x0101` | `UX_UNAUTHENTICATED` | 0 |
| `0x0102` | `UX_ACCESS_FORBIDDEN` | 0 |
| `0x0103` | `UX_REPOSITORY_UNREGISTERED` | 0 |
| `0x0104` | `UX_REVISION_NOT_FOUND` | 0 |
| `0x0105` | `UX_REPOSITORY_AMBIGUOUS` | 0 |
| `0x0106` | `UX_REQUEST_INVALID` | 0 |
| `0x0107` | `UX_SOURCE_UNAVAILABLE` | 1 |
| `0x0201` | `UX_DIALOGUE_VERSION_CONFLICT` | 0 |
| `0x0202` | `UX_DIALOGUE_BASE_STALE` | 0 |
| `0x0203` | `UX_DIALOGUE_FORBIDDEN` | 0 |
| `0x0204` | `UX_DIALOGUE_UNRESOLVED` | 0 |
| `0x0301` | `VERSION_UNSUPPORTED` | 0 |
| `0x0302` | `UNAUTHENTICATED` | 0 |
| `0x0303` | `INVALID_ARGUMENT` | 0 |
| `0x0304` | `FORBIDDEN` | 0 |
| `0x0305` | `APPROVAL_REQUIRED` | 0 |
| `0x0306` | 欠番 (`ORIGIN_REJECTED`。2026-12-25 に廃止) | |
| `0x0307` | `PIN_MISMATCH` | 0 |
| `0x0308` | `EXPIRED` | 0 |
| `0x0309` | `IDEM_CONFLICT` | 0 |
| `0x030a` | 欠番 (`EVENT_CONFLICT`。2026-12-25 に廃止) | |
| `0x030b` | `NOT_FOUND` | 0 |
| `0x030c` | `GONE` | 0 |
| `0x030d` | `STALE_CANCEL` | 0 |
| `0x030e` | `CANCEL_UNSUPPORTED` | 0 |
| `0x030f` | `PRECONDITION_FAILED` | 0 |
| `0x0310` | `NOT_READY` | 1 |
| `0x0311` | `BUSY` | 1 |
| `0x0312` | `UNAVAILABLE` | 1 |
| `0x0401` | `CHAIN_VERSION_UNSUPPORTED` | 0 |
| `0x0402` | `CHAIN_UNAUTHENTICATED` | 0 |
| `0x0403` | `CHAIN_INVALID_ARGUMENT` | 0 |
| `0x0404` | `CHAIN_FORBIDDEN` | 0 |
| `0x0405` | `CHAIN_CONFLICT` | 0 |
| `0x0406` | `CHAIN_LIMIT_EXCEEDED` | 0 |
| `0x0407` | `CHAIN_NOT_FOUND` | 0 |
| `0x0408` | `CHAIN_GONE` | 0 |
| `0x0409` | `CHAIN_CANCEL_UNSUPPORTED` | 0 |
| `0x040a` | `CHAIN_BUSY` | 1 |
| `0x040b` | `CHAIN_UNAVAILABLE` | 1 |
| `0x0501` | `SESSION_VERSION_UNSUPPORTED` | 0 |
| `0x0502` | `SESSION_UNAUTHENTICATED` | 0 |
| `0x0503` | `SESSION_INVALID_ARGUMENT` | 0 |
| `0x0504` | `SESSION_FORBIDDEN` | 0 |
| `0x0505` | `SESSION_CLOSED` | 0 |
| `0x0506` | `SESSION_BUSY` | 1 |
| `0x0507` | `SESSION_UNAVAILABLE` | 1 |
| `0x0508` | `SESSION_COMMAND_FAILED` | 失敗による |

`UNAVAILABLE` と `SESSION_UNAVAILABLE` は、待っても変わらない内部の失敗では `retryable` を 0 で送る
([サービス共通操作契約](service-operations.md#エラー))。`SESSION_COMMAND_FAILED` の `retryable` は、動かした操作の失敗に合わせる。

受け手は、知らない `code` を成功として扱わない。未知の `code` でも `flags` の `retryable` を読み、
[操作ごとの状態契約](../FORMAT_SPEC.md#状態とエラーの契約)と合わせて再送の可否を判断する。UX 価値対話契約の operation は
まだ定まっていないので、番号を割り当てていない。

## 関連する正本

- API の定義の書式: [`FORMAT_API.md`](../FORMAT_API.md)
- UX 文書の書式: [`FORMAT_UX.md`](../FORMAT_UX.md)
- 認証と token の形: [`FORMAT_AUTH.md`](../FORMAT_AUTH.md)
- 認証・通信の基盤ルール: [`RULE.md`](../RULE.md) §1

## 決まり

- 各操作の状態・エラー・再実行・復旧は [仕様書式の状態契約](../FORMAT_SPEC.md#状態とエラーの契約) に従う。提供側が現在状態を確認して契約を守る。
- 契約を変えるときは、互換規則をその契約の本文に従って判定する。互換でない変更は、当事者のサービスの対応と合わせて計画する。
- 当事者のサービスは、自分のリポジトリに契約の写しを持たず、この文書を参照する。
- ここの文書も[正本を直接参照](../spec/interface/rule-distribution.md)する。
- 契約を足すときは、上の表に当事者と状態を登録する。
- 契約は応答の意味を `code` で定め、HTTP の status に意味を持たせない。
