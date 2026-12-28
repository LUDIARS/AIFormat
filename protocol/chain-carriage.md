---
title: チェーンの運び方 (画面、子プロセス)
type: interface
service: aiformat
domain: service-protocol
status: planned
---

# チェーンの運び方 (画面、子プロセス)

[ステートフルプロセスチェーン](stateful-process-chain.md)を、[サービス間 transport](service-transport.md) 以外の経路で運ぶ形を
定める。単位、封筒、`seq`、識別、保持、取消の意味は同書のままとし、本書は入れ物だけを決める。2026-12-25 の決定による。
本書は設計の合意であり、どのサービスにも実装があることを示さない。

## どの経路を使うか

| 経路 | 使う形 |
|---|---|
| サービスとサービス。外から届かない PC が自分からつなぐ場合を含む | サービス間 transport。本書の形を使わない |
| 画面 (browser、アプリの WebView、mobile) とサービス | HTTPS で始め、WebSocket で続きを受ける |
| 自分が起動し、一回の仕事で終わる子プロセス | 標準入出力か、専用の管に、一行ずつの JSON |
| 人の端末につないだまま長く動き、サービスから仕事を受けるプログラム | サービス間 transport。登録先のサービスへ自分からつなぐ |

- 対象は C++ 版のサービスとする。TypeScript 版には入れない。
- 本書の WebSocket は画面のためのもので、サービス間 transport の WebSocket とは別の口とする。待受、認証、メッセージの形のどれも
  共用しない。画面は、サービス間 transport の待受につなげない。
- ログの追尾のような `購読` の API は本書の対象外とし、今の SSE か WebSocket のまま残す。`chain.push` に載せない。

## 封筒の JSON

封筒、`ctx`、`ReadChain`、`CancelChain` を、そのまま JSON の object にする。値の範囲は
[CBOR の規則](service-transport.md#cbor-の規則)と同じとし、小数、2^53 - 1 を超える整数、二度出る key を使わない。

error は次の形とする。`code` は `CHAIN_CONFLICT` のような名前、`retryable` は真偽、`message` は人が読む説明とする。

```json
{ "error": { "code": "CHAIN_BUSY", "retryable": true, "message": "同時に進める数の上限です" } }
```

## 画面: HTTPS

| 操作 | 口 | 本文 |
|---|---|---|
| チェーンの操作 | API の定義に書いた `POST` の path | 操作の項目と `ctx` |
| `ReadChain` | `GET /api/chains/{chain}/{call}?afterSeq=<整数>` | なし |
| `CancelChain` | `POST /api/chains/{chain}/{call}/cancel` | `cancelId`、`reason` |

- 画面は `chain` を UUID v4 で作り、`call` を `1`、`unitLimit` を `256` とする。応答が届かなかったときは、同じ `chain` で
  出し直す。二重に実行されない。
- 呼び出し元のサービスは `browser` として扱い、利用者は、そのサービスのふだんの認証で確かめる。利用者を区別しない口では
  [利用者を確かめない口](#利用者を確かめない口)に従う。
- サービス間 transport では、`browser` と `browser-guest` を名乗る相手を断る。
- 封筒を返すときは、`pending` でも `failed` でも `200` とする。`202` や `500` に写さない。要求を拒否したときだけ、下の状態で
  error を返す。
- 状態を変える操作には、これまでどおり `Origin` の確認などの [CSRF の対策](../RULE_AI_SECURITY.md)を適用する。
- HTTPS の要求は push の届け先にならない。`GET` で読んでも、WebSocket にある届け先は動かない。
- 一つの応答に収まらなければ、`pending` で途中まで返る。画面は、受け取った `seq` を `afterSeq` に入れて続きを読む。

| error | HTTP |
|---|---|
| `CHAIN_INVALID_ARGUMENT`、`CHAIN_VERSION_UNSUPPORTED` | 400 |
| `CHAIN_UNAUTHENTICATED` | 401 |
| `CHAIN_FORBIDDEN` | 403 |
| `CHAIN_NOT_FOUND` | 404 |
| `CHAIN_CONFLICT`、`CHAIN_CANCEL_UNSUPPORTED` | 409 |
| `CHAIN_GONE` | 410 |
| `CHAIN_LIMIT_EXCEEDED` | 422 |
| `CHAIN_BUSY` | 429 |
| `CHAIN_UNAVAILABLE` | 503 |

## 利用者を確かめない口

画面から始めるチェーンの持ち主は、次のどれかに決め、API の定義の「認証と認可」に書く。

| 口 | 持ち主 |
|---|---|
| 利用者を確かめる口 | その利用者 |
| 届く人の全員が、互いのチェーンを読み、取り消してよい口。同じ PC の中だけの管理画面や、入口で一人の利用者の端末だけに絞った画面など | 空 |
| それ以外。外から届く口で、ログインの前に使う操作など | チェーンの鍵 |

利用者が空のチェーンは、`chain` を知っていれば、その口に届く誰でも読める。`chain` は記録や URL に現れる識別であり、秘密ではない。
空にしてよいか迷うときは、鍵を使う。

### チェーンの鍵

鍵は、チェーンを始めた画面だけがその続きを読めるようにする値で、利用者が誰かを示さない。

- 画面は、始めるチェーンごとに、暗号用の乱数で 32 byte を作る。同じ `chain` で出し直すときは同じ鍵を使い、ほかのチェーンに使い回さない。
- 鍵は、`=` を付けない base64url (43 文字) にして、始める `POST`、`ReadChain`、`CancelChain` のそれぞれの header で送る。header の名前は
  サービスが決めて API の定義に書く。URL、本文、cookie に入れない。
- 画面は、鍵をそのページのメモリにだけ置く。ページを閉じたら続きは読めない。
- サービスは、鍵の byte 列の SHA-256 だけを持ち主として保存する。鍵そのものを、保存にも、記録にも、応答にも書かない。
  持ち主の値は、利用者の識別と重ならない形にする。
- 鍵が無いか形が違う要求は `CHAIN_UNAUTHENTICATED`、始めたときと違う鍵の `ReadChain` と `CancelChain` は `CHAIN_NOT_FOUND` で断る。
  後者は、存在しない `chain` と見分けられないようにする。
- 鍵で始められる操作を API の定義に並べ、ほかの操作は鍵だけでは受けない。鍵を、ログインした利用者の資格の代わりにしない。
- 呼び出し元のサービスは `browser-guest` とし、同時に進める数の上限を `browser` と分ける。ログインしていない要求が、利用者の
  操作の枠を使い切らないようにする。
- 始める操作には、送り元ごとの回数の上限を付け、API の定義に書く。
- 一つの要求に利用者の資格と鍵の両方があれば、利用者の資格で確かめる。鍵で始めたチェーンは、その画面でログインした後も、
  利用者の資格を付けずに鍵で読む。
- 続きは `GET` の `ReadChain` で受ける。鍵は WebSocket で使わない。
- 結果に token などの資格を含む操作は、`durable` を [`status-only`](stateful-process-chain.md#呼ばれた側が再起動したとき) とする。

## 画面: WebSocket

一つの text のメッセージに、次の JSON を一つ入れる。`requestId` は 1 以上の整数で、その接続で応答か push を待っている
要求の間で重ならないようにする。

| `type` | 向き | ほかの項目 |
|---|---|---|
| `chain.read` | 画面 → サービス | `requestId, chain, call, afterSeq` |
| `chain.cancel` | 画面 → サービス | `requestId, chain, call, cancelId, reason` |
| `chain.response` | サービス → 画面 | `requestId` と、`envelope`。`chain.cancel` への答えでは `cancel:{ disposition, chainState, seq }` |
| `chain.push` | サービス → 画面 | `requestId, envelope` |
| `chain.error` | サービス → 画面 | `requestId, code, retryable, message` |

- 届け先、`requestId` の使い回し、切断の後の読み直しは、サービス間 transport の
  [`push`](service-transport.md#push) と同じとする。
- 待っていない `requestId` の push は、出していない番号でも終わった番号でも捨て、接続は保つ。サービス間 transport のように
  切らない。画面の番号は 16 bit に限られず、使い回さずに済むためである。
- **画面は、HTTPS の応答が `pending` なら、つないである WebSocket に `chain.read` を送る。** 以後の続きは push で届く。
  チェーンの開始は HTTPS だけとし、WebSocket では受けない。表に無い `chain.` の種別が届いたら、接続を切る。
- 接続の始めに、`Origin` と利用者を確かめる。利用者の証明が失効したら接続を切る。
- 一つのメッセージは 1 MiB までとする。
- WebSocket をつなげない画面は、`GET` の `ReadChain` を 2 秒以上の間隔で繰り返す。
- 既にある WebSocket に相乗りしてよい。`type` が `chain.` で始まるものを、この表のものとして扱う。

## 子プロセス

起動する側を呼ぶ側、子プロセスを呼ばれる側とする。一回の起動が一つのチェーンの操作になる。

- 子プロセスは、`{ "type": "response" }`、`{ "type": "push" }`、`{ "type": "error" }` と WebSocket と同じ項目を持つ JSON を、
  一行に一つ書く。`requestId` は付けない。
- 書く先は標準出力とする。標準出力を人に見せる端末として使うプログラムでは、起動する側が別の管を渡し、そこへ書く。
  記録や進み具合の表示は標準エラー出力に書く。
- 操作の項目と `ctx` は、標準入力の最初の一行で渡す。資格情報を引数に入れない。
- 取り消すときは、`{ "type": "cancel", "cancelId": "...", "reason": "..." }` を標準入力に一行書く。決めた時間内に終わらなければ、
  起動する側がプロセスを止め、止まった単位の `effect` を `unknown` とする。
- 終端の封筒を書かずに終わったら、起動する側は、自分の木でその単位を `failed` (`error.kind` は `interrupted`、`effect` は
  `unknown`) にする。終了コードから結果を決めない。
- `ReadChain` は無い。子プロセスの `durable` は `false` とする。

人が端末で使う CLI の表示は本書の対象外とする。人に見せるときは封筒を読みやすい形にし、`--json` のときだけ上の形で書く。

## 受け入れケース

以下は後続実装で実行するケースであり、本書の追加では実行しない。

| 入力・状況 | 期待結果 |
|---|---|
| 画面が 30 秒かかる操作を始める | HTTPS は規定時間で `200` の `pending`。`chain.read` の後、続きが push で届く |
| 応答を受け取る前に画面を再読み込みし、同じ `chain` で出し直す | 実行は一度だけ。今の封筒が返る |
| WebSocket で受けている間に、`GET` の `ReadChain` を送る | 両方に答える。続きは WebSocket に届き続ける |
| ほかの利用者が、知っている `chain` を読む | 404。存在しないものと見分けられない |
| ログインの前に始めたチェーンを、`chain` だけを知る人が鍵なしで読む | 401。チェーンがあるかどうかは分からない |
| 同じチェーンを、違う鍵で読むか取り消す | 404。存在しないものと見分けられず、仕事は止まらない |
| ログインの前に始めた画面が、応答を受け取れず、同じ `chain` と鍵で出し直す | 実行は一度だけ。今の封筒が返る |
| 鍵だけで、利用者の要る操作を始める | 401。仕事を始めない |
| ログインしていない要求が `browser-guest` の上限まで始める | 次は `CHAIN_BUSY`。ログインした利用者の操作は始められる |
| サービス間 transport の相手が `browser-guest` を名乗る | 断る |
| 画面が、表に無い `chain.` の種別を送る | 受け付けず、接続を切る |
| 画面が、サービス間 transport の待受へつなぐ | `Origin` を見て断られる |
| 仕事が `failed` で終わる | HTTP は `200`。`chainState` が `failed` |
| 子プロセスが途中で落ちる | 呼ぶ側の木では `interrupted`、`effect` は `unknown` |
