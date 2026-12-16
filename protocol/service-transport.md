---
title: サービス間 transport
type: interface
service: aiformat
domain: service-protocol
status: planned
---

# サービス間 transport

`protocol/` の契約をサービスとサービスの間で運ぶ土台を定める。2026-12-16 の決定で、サービス間の
要求と応答は HTTP に載せず、**TCP + TLS 1.3 の相互認証の上の独自フレーム**で運ぶ。
本書は設計の合意であり、どのサービスにも実装があることを示さない。

判断の優先順位は **情報の機密性 > 高速性 > 可読性** とする。

## 対象

| 経路 | 扱い |
|---|---|
| `protocol/` の契約を運ぶサービス間 (server と server) の通信 | 本書に従う |
| browser や mobile とサービスの間 | 本書の対象外。[RULE_TECH_STACK.md](../RULE_TECH_STACK.md) のフロントエンドの経路 (HTTPS / WebSocket) のまま |
| 各サービスと Cernere の間の常時セッション | 本書に従う (「Cernere との常時セッション」) |
| 各サービスの既存の API (Cernere の `/api/auth/*` など) | 本書の対象外。本書は既存の API を置き換える計画を含まない |

契約は、どの operation を本書の transport で運ぶかを自分の本文に書く。

## 経路の保護

- **TLS 1.3 だけを使う。** 1.2 以下へ下げて接続しない。
- **暗号を自作しない。** handshake、鍵交換、暗号化は TLS の実装 (OpenSSL 3) をそのまま使う。
  独自にするのは、その上のフレームだけである。
- **両端が相手を認証する。** server だけでなく client も鍵を示し、双方が相手の鍵を検証する。
  検証を無効にする設定を実装に持たせない。
- **専用の ALPN を使う。** ALPN が一致しない接続は handshake で失敗させる。
- **early data (0-RTT) を送らず、受け取らない。** early data は再送できるためである。
- **TLS を終端する中継を経路に置かない。** 相互認証は両端の間で成立させる。TCP をそのまま運ぶ中継
  (Tailscale、Cloudflare Tunnel の TCP、Cloudflare Mesh など) は使える。中継の内側にあることを
  認証の根拠にしない ([RULE_AI_SECURITY.md](../RULE_AI_SECURITY.md) §3.0)。

TLS の相互認証が示すのは接続の相手だけである。要求ごとの主体と権限は、次節の `auth` で要求ごとに
検証する (同 §3.0「要求ごとに検証する」)。

## フレーム

接続の上を、次の形のフレームが両方向に流れる。数値は big-endian とする。

| field | bytes | 内容 |
|---|---|---|
| `length` | 4 | この field より後ろの bytes 数 (`kind` + `requestId` + `body`) |
| `kind` | 1 | フレームの種類 |
| `requestId` | 4 | 要求と応答を対応させる番号 |
| `body` | `length - 5` | UTF-8 の JSON。`ping` / `pong` では空 |

| `kind` | 名前 | 向き | `body` |
|---|---|---|---|
| 1 | `request` | client → server | 要求 |
| 2 | `response` | server → client | 契約が定める成功応答 |
| 3 | `error` | server → client | error envelope |
| 4 | `ping` | 両方向 | 空 |
| 5 | `pong` | 両方向 | 空。`ping` の `requestId` を返す |

`body` を JSON にするのは、自作するデコーダを 9 bytes の header だけに留めるためである。JSON の解釈は
[RULE_TECH_STACK.md](../RULE_TECH_STACK.md) のスタック表にあるライブラリに任せる。`body` を binary に
変える変更は互換でないので、ALPN の版を上げて行う。

受け手は次のとおり扱う。

| 状況 | 扱い |
|---|---|
| `length` が 5 未満、または上限を超える | `body` を読まずに接続を切る |
| 未知の `kind` | 接続を切る |
| `request` の `body` が JSON として読めない、または必須 field が無い | `error` の `TRANSPORT_MALFORMED` を返す。接続は保つ |
| `request` の `operation` を受け手が提供していない | `error` の `TRANSPORT_OPERATION_UNKNOWN` を返す |

フレームのデコーダは外部由来の入力を読む。[RULE_TECH_STACK.md](../RULE_TECH_STACK.md) の Lorica の
上限と、[RULE_CODE_CPP.md](../cpp/RULE_CODE_CPP.md) §C2.6 (縮小変換) と §C3.8 (fuzz とコーパス回帰) を
適用する。

## 要求と応答

`request` の `body` は次の形とする。

```json
{
  "operation": "ux.documents.read",
  "contractVersion": 1,
  "auth": { "service": "<呼び出し元 service の資格情報>", "subject": "<利用者 subject の証明>" },
  "params": {}
}
```

| field | 内容 |
|---|---|
| `operation` | 契約が定める操作の名前 |
| `contractVersion` | その契約の版 |
| `auth.service` | 呼び出し元 service の資格情報。必須 |
| `auth.subject` | 利用者 subject の証明。利用者のいない要求では省く |
| `params` | 契約が定める入力 |

- server は一つの `request` に、同じ `requestId` の `response` か `error` を一つだけ返す。
- client は一つの接続で複数の `request` を同時に出せる。`requestId` は、その接続で応答を待っている
  要求の間で重ならないようにする。server は応答を要求の順に返すとは限らない。
- `auth` は要求ごとに検証する。接続の最初に一度だけ検証して、その結果を後続の要求に使い回さない。
- `auth` の値と `params` の本文をログに出さない。

`error` の `body` は次の envelope とする。`code` が正本であり、HTTP の status を使わない。

```json
{ "error": { "code": "TRANSPORT_MALFORMED", "message": "Request body is not valid JSON", "retryable": false, "diagnostics": [] } }
```

本書が定める `code` は `TRANSPORT_MALFORMED` と `TRANSPORT_OPERATION_UNKNOWN` の二つである。
それ以外の `code` は各契約が定める。`retryable` は、要求を変えずに時間を置いて送り直せば成功し得る
場合だけ true とする。本書の二つの `code` はどちらも false である。

## 接続の維持

- 接続は張ったまま使い、要求ごとに張り直さない。handshake の費用を要求ごとに払わないためである。
- 通信が無い接続の生存は `ping` で確かめる。`pong` が返らなければ接続を切って張り直す。
- サービスとサービスの間の接続の切断は、通常の事象として扱う。中継によっては接続が張り直される。
  張り直した接続では handshake からやり直す。Cernere との常時セッションの切断は次節のとおり扱いが異なる。
- 応答を受け取る前に接続が切れた読取の要求は、張り直した接続で送り直してよい。書き込みを運ぶ契約は、
  送り直しの扱いを自分の本文で定める。

## Cernere との常時セッション

乗っ取りの危険をほぼ無くすため、本書の transport を使うサービスは Cernere との間に常時接続のセッションを
保ち、**そのセッションが切れたら、そのサービスにある利用者セッションをすべて失効させる**。
可用性より機密性を優先した決定である。

- **セッションは本書の transport の接続で保つ。** サービスは起動時に Cernere とのセッションを張り、
  張れるまで利用者の要求を受け付けない。
- **切れたら、その時点で失効させる。** 切断、`pong` の無応答、TLS の失敗など、理由を問わない。
  猶予の時間を置かない。
- **双方が失効させる。** サービスは、自分が持つ利用者セッションと、利用者に結び付く認可結果と証明を
  すべて捨てる。Cernere は、そのサービスの利用者セッションと、そのサービス向けに発行した利用者の証明を
  すべて失効させる。
- **張り直しても戻さない。** セッションを張り直した後も、失効させた利用者セッションは復活させない。
  利用者は再認証する。
- **受け手は Cernere に確かめる。** `auth.subject` を受け取ったサービスは、自分の Cernere との
  セッションを通じて、その証明が失効していないことを確かめる。自分のセッションが切れている間は
  確かめられないので、利用者 subject を要する要求を拒否する
  ([RULE_AI_SECURITY.md](../RULE_AI_SECURITY.md) §3.0 の fail-closed)。

この決定により、Cernere との経路の瞬断、Cernere の再起動や配備のたびに、影響を受けたサービスの利用者は
全員が再認証になる。Cernere が止まれば、全サービスの利用者が対象になる。

## 運用

HTTP の道具 (curl、proxy のログ) では中身を確かめられない。実装するサービスは次を持つ。

- フレームを人が読める形で出す道具。`auth` の値は出さない。
- 正常、`length` の上限超過、5 未満の `length`、未知の `kind`、JSON でない `body` のテスト用の bytes 列。

## 採らなかった案

| 案 | 採らなかった理由 |
|---|---|
| HTTP + TLS のまま | TLS を終端する proxy を経路に置けるので平文の区間が生まれ得る。URL と query が中継のログに残る |
| QUIC の上の独自フレーム | 暗号は同じ TLS 1.3 で、機密性は上がらない。QUIC の利点は損失の多い回線で出るので、サービス間では出にくい。[RULE_TECH_STACK.md](../RULE_TECH_STACK.md) のスタック表に QUIC の実装が無く、依存を足す必要がある。UDP を通さない中継がある ([RULE_SRE.md](../RULE_SRE.md) §1.5) |
| `body` を binary にする | 自作のデコーダが増える。この契約群の処理時間は読取と検査が大半で、JSON の解釈は支配的でない |

フレームは一つの要求に一つの応答を `requestId` で対応させるだけなので、client まで伸ばす必要が出たときに
QUIC の stream へ載せ替える余地を残している。載せ替えは別の決定とする。

## 未確定

次は本書では未確定であり、実装の着手前に後続 task で確定する。

- **両端の鍵の発行、登録、検証の方式。** Cernere の workload 認証局は X.509 の証明書を発行しない。
  拠点が生成した Ed25519 公開鍵の登録、主体・宛先・操作・資源の完全一致の grant、宛先が毎回 Cernere へ
  照会する有効 60 秒の token を持つ (Cernere `spec/feature/workload-authority.md`)。これを TLS の
  相互認証へどう結ぶか (登録済みの鍵との照合、証明書の形式、client が server の鍵を得る方法) を決める。
- **`auth.service` に入れる資格情報の種類。** [FORMAT_AUTH.md](../FORMAT_AUTH.md) §1.2 の Tool JWT は
  宛先を限定する claim を持たず、Tool Client を発行する API が 2026-12-16 時点の Cernere の server に無い。
  Cernere には宛先 (`aud`) と scope を持つ有効 15 分の service token があり、発行の API も実装されている
  (Cernere `spec/feature/service-token.md`、[FORMAT_AUTH.md](../FORMAT_AUTH.md) §1.1)。どちらを使うかを
  決める。
- **資格情報を接続へ束縛するか。** 束縛する場合の方式 (TLS の exporter の値を証明に含めるなど)。
- **Cernere との常時セッションの wire。** Cernere 側の待受、失効を他のサービスへ伝える方式、既存の
  利用者の常時接続セッション ([RULE.md](../RULE.md) §1.1) との関係。
- **Cernere の計画的な再起動や配備のときも、同じく全利用者を失効させるか。**
- **ALPN の ID と待受 port。**
- **`length` の上限値と `ping` の間隔。**

## 受け入れケース

以下は後続実装で実行するケースであり、本書の追加では実行しない。

| 入力・状況 | 期待結果 |
|---|---|
| TLS 1.2 で接続 | handshake が失敗する |
| client が鍵を示さない、または検証できない鍵を示す | handshake が失敗する。フレームを一つも読まない |
| ALPN が一致しない | handshake が失敗する |
| early data を付けた接続 | early data を受理しない |
| 経路に TLS を終端する中継がある | 相互認証が成立せず、接続できない |
| `length` が上限を超えるフレーム | `body` を読まずに接続を切る |
| `length` が 5 未満のフレーム | 接続を切る |
| 未知の `kind` | 接続を切る |
| JSON でない `request` | `TRANSPORT_MALFORMED`。接続は保つ |
| 提供していない `operation` | `TRANSPORT_OPERATION_UNKNOWN` |
| 一つの接続で二つの要求を出し、応答が逆の順に返る | `requestId` で対応できる |
| 有効な `auth` の要求の後に、`auth.service` の無い要求 | 後の要求を拒否する。前の検証結果を使い回さない |
| 応答の前に接続が切れた読取の要求 | 張り直した接続で送り直せる |
| `ping` に `pong` が返らない | 接続を切って張り直す |
| サービスが Cernere とのセッションを張れていない | 利用者の要求を受け付けない |
| サービスと Cernere のセッションが切れる | そのサービスの利用者セッションが、サービス側と Cernere 側の両方ですべて失効する |
| セッションを張り直した後に、切れる前の利用者セッションで要求 | 拒否する。利用者は再認証する |
| 発行元のサービスのセッションが切れる前に発行された `auth.subject` を、切れた後に受け取る | 受け手は Cernere に確かめて拒否する |
| 受け手自身の Cernere とのセッションが切れている間に、`auth.subject` の付いた要求を受け取る | 拒否する。subject 無しへ読み替えない |

## 後続所有者

本書の transport を使う契約の当事者が、自分のサービスに実装を持つ。共通の実装をどこに置くか
(Portus など) は後続 task で決める。各 repository は着手前に Concordia の
`spec/feature/task-workflow.md` §2.1 (md 正本・本文のみ) 形式の task をその repository に新規保存する。
