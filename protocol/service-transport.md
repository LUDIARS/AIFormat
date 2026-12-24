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
2026-12-17 の決定で、フレームの中身は JSON をやめ、バイナリにした。
2026-12-25 の決定で、規定時間内に終わらない仕事の続きを server から送る `push` を加えた
([ステートフルプロセスチェーン](stateful-process-chain.md))。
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
- **専用の ALPN を使う。** ID は `ludiars-service/2` とする。運ぶ契約ごとには分けない。ALPN が一致しない接続は
  handshake で失敗させる。
- **early data (0-RTT) を送らず、受け取らない。** early data は再送できるためである。
- **TLS を終端する中継を経路に置かない。** 相互認証は両端の間で成立させる。TCP をそのまま運ぶ中継
  (Tailscale、Cloudflare Tunnel の TCP、Cloudflare Mesh など) は使える。中継の内側にあることを
  認証の根拠にしない ([RULE_AI_SECURITY.md](../RULE_AI_SECURITY.md) §3.0)。

TLS の相互認証が示すのは接続の相手だけである。要求ごとの主体と権限は、要求の `serviceAuth` と
`subjectAuth` で要求ごとに検証する。主体・宛先・操作・資源を確かめる (同 §3.0「要求ごとに検証する」)。
利用者の権限を委ねる場合、自分宛ての token を転送せず、宛先を限定した証明を使う
([FORMAT_AUTH.md](../FORMAT_AUTH.md) §2.3)。接続相手と各証明をどう対応付けるかは「未確定」を参照。

## フレーム

接続の上を、次の形のフレームが両方向に流れる。数値はすべて符号なしの big-endian とする。

| field | bytes | 内容 |
|---|---|---|
| `length` | 4 | この field より後ろの bytes 数 (`kind` + `requestId` + `body`) |
| `kind` | 1 | フレームの種類 |
| `requestId` | 4 | 要求と応答を対応させる番号 |
| `body` | `length - 5` | `kind` ごとに次節の配置。`ping` / `pong` では空 |

| `kind` | 名前 | 向き | `body` |
|---|---|---|---|
| 1 | `request` | client → server | 要求 |
| 2 | `response` | server → client | 契約が定める成功応答 |
| 3 | `error` | server → client | error |
| 4 | `ping` | 両方向 | 空 |
| 5 | `pong` | 両方向 | 空。`ping` の `requestId` を返す |
| 6 | `push` | server → client | `pending` で答えた要求の続き |

`request`、`response`、`error`、`push` の `body` はいずれも圧縮せずに送る。

`body` は二つの部分から成る。認証の前に読む部分は、固定長の数値と、長さを前置した bytes 列だけにする。
操作ごとに形が変わる部分は CBOR (RFC 8949) にする。こう分けるのは次の理由による。

- 受け手が認証を確かめる前に読むものを、決まった長さの数値と、中身を解釈しない bytes 列に限る。
  認証していない相手の入力を、汎用の解析器にかけない。
- 自作のデコーダが読むのは固定長の部分だけに留める。CBOR の解釈は
  [RULE_TECH_STACK.md](../RULE_TECH_STACK.md) のスタック表にあるライブラリ (nlohmann_json) に任せる。
- 本文のような長い文字列を、escape せずに長さ付きで運ぶ。

フレームの配置を変える変更と、`kind` を足す変更は互換でないので、ALPN の版 (`/` の後ろの数字) を上げて行う。
版 2 は `push` を足した版である。版 1 で接続しない。

## 要求、応答、error

### request

| field | bytes | 内容 |
|---|---|---|
| `operation` | 2 | 操作の番号 ([README.md](README.md)「番号の割り当て」) |
| `contractVersion` | 2 | その契約の版 |
| `serviceAuthLength` | 2 | 次の field の bytes 数 |
| `serviceAuth` | 可変 | 呼び出し元 service の資格情報。発行された文字列の bytes をそのまま入れる |
| `subjectAuthLength` | 2 | 次の field の bytes 数。利用者のいない要求では 0 |
| `subjectAuth` | 可変 | 利用者 subject の証明 |
| `params` | 残り | 契約が定める入力。CBOR の map 一つ。入力が無ければ空の map |

### response

`body` の全体が、契約が定める成功応答の CBOR の map 一つである。

### error

| field | bytes | 内容 |
|---|---|---|
| `code` | 2 | error の番号 ([README.md](README.md)「番号の割り当て」) |
| `flags` | 1 | 最下位 bit が `retryable`。残りの bit は 0 で送り、受け手は読まない |
| `messageLength` | 2 | 次の field の bytes 数 |
| `message` | 可変 | 人が読む説明。UTF-8。処理の分岐に使わない |
| `diagnostics` | 残り | 契約が定める診断。CBOR の配列一つ。無ければ空の配列 |

`code` が正本であり、HTTP の status を使わない。`retryable` は、要求を変えずに時間を置いて送り直せば
成功し得る場合だけ 1 とする。再送の判断には[操作ごとの状態契約](../FORMAT_SPEC.md#状態とエラーの契約)も適用する。
`retryable` は副作用が未発生であることを保証しない。通信層だけで業務操作を再実行せず、
提供側は再度受けた要求についても認証・認可を経て現在状態を確認し、契約に従って処理する。

### push

`body` の全体が CBOR の map 一つで、[ステートフルプロセスチェーンの封筒](stateful-process-chain.md#封筒)を入れる。
`requestId` には、`pending` で答えた要求の番号を入れる。

- server は、`chainState` が `pending` の `response` を返した要求のうち、[今の届け先](stateful-process-chain.md#接続が切れたとき)にだけ、
  その `response` より後に `push` を送る。`chainState` が `pending` でない封筒を送ったら、その要求には何も送らない。
- client は、`pending` で答えられた要求の `requestId` を、`chainState` が `pending` でない `push` を受け取るまで使い回さない。
  例外として、同じ接続で届け先をほかの要求へ移したときは、元の要求と移した要求の両方の応答を受け取れば、元の番号を
  使い回せる。別の接続へ移したときは、前の接続ではその番号を使わない。
- 続きを送れるのは、要求を受け取った接続だけとする。接続が切れたら、client が
  [`ReadChain`](stateful-process-chain.md#接続が切れたとき) で受け取り直す。
- client から server へは `push` を送らない。

### CBOR の規則

- 一つの field に data item を一つだけ入れる。item の後ろに bytes を残さない。
- 使う型は、整数、text string、配列、map、`true` / `false` / `null` に限る。浮動小数点数、byte string、
  tag、`undefined` を使わない。
- map の key は text string とし、一つの map に同じ key を二度入れない。
- 長さを確定した形 (definite length) で符号化し、整数は最短の形にする。
- 受け手は、map 一つでないか、上のどれかに反する `params` を `TRANSPORT_MALFORMED` で拒否する。入れ子の深さと要素数には
  [RULE_TECH_STACK.md](../RULE_TECH_STACK.md) の Lorica の上限を適用する。

hash や commit ID のような値は、byte string ではなく hex の text string で運ぶ。browser へ JSON で返す
経路と同じ値になり、契約が field の形を二通り持たずに済む。契約の文書は、CBOR の中身を JSON の表記で
示す。

### 受け手の扱い

受け手は次の順に読む。各契約で CBOR の解釈より前に定めた判定（対応する版の確認など）を先に行う。
`serviceAuth` と `subjectAuth` の検証が済むまで、`params` を CBOR として解釈しない。

| 状況 | 扱い |
|---|---|
| `length` が 5 未満、または上限を超える | `body` を読まずに接続を切る |
| 未知の `kind` | 接続を切る |
| `request` の固定長の部分が `body` に収まらない、または長さの field が残りの bytes 数を超える | `error` の `TRANSPORT_MALFORMED` を返す。接続は保つ |
| `request` の `operation` を受け手が提供していない | `error` の `TRANSPORT_OPERATION_UNKNOWN` を返す |
| `serviceAuthLength` が 0、または資格情報や証明を検証できない | その契約が定める認証の error を返す。`params` を解釈しない |
| `params` が「CBOR の規則」に反する | `error` の `TRANSPORT_MALFORMED` を返す。接続は保つ |
| client が、配置に合わない `response`、`error`、`push` を受け取る | client は接続を切る |
| client が、待っていない `requestId` の `push` を受け取る | client は捨てる。接続は保つ |
| server が `push` を受け取る | server は接続を切る |
| `request` の `requestId` が、応答か `push` を待っている要求と重なる | server は接続を切る |

- server は一つの `request` に、同じ `requestId` の `response` か `error` を一つだけ返す。
  [チェーンの操作](stateful-process-chain.md#用語)が `pending` で答えたときの続きは、二つ目の `response` ではなく `push` で送る。
- 実行トレースを返す操作は、チェーンの操作とする。起点の一つの要求が一つのチェーンを開始する。
  応答には、その要求に由来する応答時点までの全単位のトレースと、同じ時点のチェーン全体の状態を入れる。
  その後に変わった単位は `push` で送る。
  トレースには、各サービスの呼び出しごとに、何を依頼したか（req）と、それに対してどのような処理結果が
  返ったか（res）を組にして記す。まだ応答が返っていない呼び出しも req を残し、対応する res は未観測とする。
  未観測はその呼び出しの応答についての記録であり、チェーン全体の状態とは区別する。後から観測したら、その行を新しい行で置き換える。
  各呼び出しの req と res は、その接続で応答待ちの `requestId` で対応付ける。接続をまたいで番号だけで照合しない。
  トレースには起点の呼び出し元への返却が許された処理内容だけを記す。資格情報、利用者の証明、
  返却を許可していない項目、生のフレーム、他の要求の履歴は含めない。まだ始めていない単位は、
  `accepted` の行として、実行したものと区別して入れる。
  規定時間に達したら、終わるのを待たずに、そこまでの全トレースと現在状態を `pending` で返す。
  規定時間の経過だけを理由に実行を停止せず、失敗や取消とも判定しない。
- client は一つの接続で複数の `request` を同時に出せる。`requestId` は、その接続で応答か `push` を待っている
  要求の間で重ならないようにする。server は応答を要求の順に返すとは限らない。
- `serviceAuth` と `subjectAuth` は要求ごとに検証する。接続の最初に一度だけ検証して、その結果を後続の
  要求に使い回さない。`push` は、送る直前に、[チェーンの認可](stateful-process-chain.md#認証と認可)を確かめる。
- `serviceAuth` と `subjectAuth` の値、`params` の本文をログに出さない。

フレームのデコーダは外部由来の入力を読む。[RULE_TECH_STACK.md](../RULE_TECH_STACK.md) の Lorica の
上限と、[RULE_CODE_CPP.md](../cpp/RULE_CODE_CPP.md) §C2.6 (縮小変換) と §C3.8 (fuzz とコーパス回帰) を
適用する。

### 例

`operation` が `0x0101`、`contractVersion` が 1、`serviceAuth` が 3 bytes の `SVC` (例のための仮の値)、
`subjectAuth` 無し、`params` が `{ "projectId": "demo" }`、`requestId` が 7 の `request` は、次の 36 bytes に
なる。

```
00 00 00 20                                        length = 32
01                                                 kind = request
00 00 00 07                                        requestId = 7
01 01                                              operation = 0x0101
00 01                                              contractVersion = 1
00 03  53 56 43                                    serviceAuth (3 bytes)
00 00                                              subjectAuth 無し
a1 69 70 72 6f 6a 65 63 74 49 64 64 64 65 6d 6f    params
```

上は配置の例で、仮の資格情報が認証に通ることを示さない。次は別の要求への応答例である。
`requestId` が 7 で、認証などの先行判定を通過し、`params` の map の後ろに余分な bytes がある場合、
`TRANSPORT_MALFORMED`、`retryable` 無し、`message` が `bad params`、診断無しで答える `error` は、
次の 25 bytes になる。

```
00 00 00 15                       length = 21
03                                kind = error
00 00 00 07                       requestId = 7
00 01                             code = 0x0001
00                                flags
00 0a  62 61 64 20 70 61 72 61 6d 73   message (10 bytes)
80                                diagnostics = []
```

## 接続の維持

- 待受 port に共通の番号を決めない。一つの host に複数のサービスが載るので、サービスごとに
  PORT-MAP に従って割り当て ([RULE_SRE.md](../RULE_SRE.md) §1.1)、接続する側へ設定で渡す。
- 接続は張ったまま使い、要求ごとに張り直さない。handshake の費用を要求ごとに払わないためである。
- 通信が無い接続の生存は `ping` で確かめる。`pong` が返らなければ接続を切って張り直す。
- サービスとサービスの間の接続の切断は、通常の事象として扱う。中継によっては接続が張り直される。
  張り直した接続では handshake からやり直す。Cernere との常時セッションの切断は次節のとおり扱いが異なる。
- 応答を受け取る前に接続が切れた読取の要求は、操作契約が許せば張り直した接続で送り直せる。
  書き込みの再実行を許す契約は、[状態とエラーの契約](../FORMAT_SPEC.md#状態とエラーの契約)に従い、
  同じ処理の識別方法、判断するサービス、重複した副作用の防止方法と打ち切り条件を定める。
  切断だけで失敗と判定せず、接続内の `requestId` だけで同じ処理と判断しない。
- チェーンの操作では、切断の後に、まず `ReadChain` で続きを受け取る。要求を出し直してよい条件は
  [同じ要求の識別](stateful-process-chain.md#同じ要求の識別)に従う。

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
- **受け手は Cernere に確かめる。** `subjectAuth` を受け取ったサービスは、自分の Cernere との
  セッションを通じて、その証明が失効していないことを確かめる。自分のセッションが切れている場合も、
  接続中に失効の有無を確認できない場合も、証明の付いた要求を拒否する。
  利用者 subject を要する要求を証明なしで通さない
  ([RULE_AI_SECURITY.md](../RULE_AI_SECURITY.md) §3.0 の fail-closed)。

[Cernere の署名検証鍵の配布と交代](https://github.com/LUDIARS/Cernere/blob/dce9070d0306c0e60385aaf9a5ad560a7946f532/spec/setup/paseto-keys.md#L62)
は PASETO の署名を検証するためのもの。旧鍵で署名を検証できても、利用者の証明が失効していないことは分からない。
[workload の失効照会](https://github.com/LUDIARS/Cernere/blob/dce9070d0306c0e60385aaf9a5ad560a7946f532/spec/feature/workload-authority.md#L38)
は workload 用であり、本書の `subjectAuth` の照会方式は未確定である。

この決定により、Cernere との経路の瞬断、Cernere の再起動や配備のたびに、影響を受けたサービスの利用者は
全員が再認証になる。Cernere が止まれば、全サービスの利用者が対象になる。

## 運用

HTTP の道具 (curl、proxy のログ) では中身を確かめられず、フレームは人が目で読めない。実装する
サービスは次を持つ。

- フレームを人が読める形で出す道具。番号を名前に直して表示する。`serviceAuth` と `subjectAuth` の値は
  出さない。
- 正常 (`push` を含む)、`length` の上限超過、5 未満の `length`、未知の `kind`、残りを超える長さの field、
  「CBOR の規則」に反する `params` のテスト用の bytes 列。

## 採らなかった案

| 案 | 採らなかった理由 |
|---|---|
| HTTP + TLS のまま | TLS を終端する proxy を経路に置けるので平文の区間が生まれ得る。URL と query が中継のログに残る |
| QUIC の上の独自フレーム | 暗号は同じ TLS 1.3 で、機密性は上がらない。QUIC の利点は損失の多い回線で出るので、サービス間では出にくい。[RULE_TECH_STACK.md](../RULE_TECH_STACK.md) のスタック表に QUIC の実装が無く、依存を足す必要がある。UDP を通さない中継がある ([RULE_SRE.md](../RULE_SRE.md) §1.5) |
| `body` の全体を JSON にする (2026-12-16 の案) | 受け手が認証を確かめる前に、相手の送った JSON の全体を汎用の解析器にかけることになる。長い本文を escape して運ぶ |
| `body` の全体を自作の配置にする | 入力と応答は操作ごとに入れ子と任意の項目を持つ。手書きのデコーダが操作の数だけ増える |
| `operation` と `code` を文字列のまま運ぶ | 固定長にならない。番号にすると割り当ての台帳が要るが、[README.md](README.md) の「番号の割り当て」で持つ |

フレームは一つの要求に、応答とその続きを `requestId` で対応させるだけなので、client まで伸ばす必要が出たときに
QUIC の stream へ載せ替える余地を残している。載せ替えは別の決定とする。

## 未確定

次は本書では未確定であり、実装の着手前に後続 task で確定する。

- **両端の鍵の発行、登録、検証の方式。** Cernere の workload 認証局は X.509 の証明書を発行しない。
  拠点が生成した Ed25519 公開鍵の登録、主体・宛先・操作・資源の完全一致の grant、宛先が毎回 Cernere へ
  照会する有効 60 秒の token を持つ (Cernere `spec/feature/workload-authority.md`)。これを TLS の
  相互認証へどう結ぶか (登録済みの鍵との照合、証明書の形式、client が server の鍵を得る方法) を決める。
- **`serviceAuth` に入れる資格情報の種類。** [FORMAT_AUTH.md](../FORMAT_AUTH.md) §1.2 の Tool JWT は
  宛先を限定する claim を持たず、Tool Client を発行する API が 2026-12-16 時点の Cernere の server に無い。
  Cernere には宛先 (`aud`) と scope を持つ有効 15 分の service token があり、発行の API も実装されている
  (Cernere `spec/feature/service-token.md`、[FORMAT_AUTH.md](../FORMAT_AUTH.md) §1.1)。どちらを使うかを
  決める。
- **資格情報を接続へ束縛するか。** 束縛する場合の方式 (TLS の exporter の値を証明に含めるなど)。
- **Cernere との常時セッションの wire。** Cernere 側の待受、失効を他のサービスへ伝える方式、既存の
  利用者の常時接続セッション ([RULE.md](../RULE.md) §1.1) との関係。
- **計画停止の例外を設けるか。** 現行の設計では計画的な再起動・配備でも切断時に失効する。
  例外は合意されていない。
- **CBOR を読み書きするライブラリの入口。** nlohmann_json は CBOR を扱える。Portus の `json` が CBOR を
  扱えるかは確かめていない。扱えなければ、Portus に入口を足すか、nlohmann_json を直接使うかを決める。
- **重複した key と、許していない型の検出の実装。** nlohmann_json の通常の読み込みは、同じ key が二度
  あっても後の値を採って通す。「CBOR の規則」の拒否を、SAX の読み込みで行うか、別の方法で行うかを決める。
- **`length` の上限値と `ping` の間隔。**

## 受け入れケース

以下は後続実装で実行するケースであり、本書の追加では実行しない。

| 入力・状況 | 期待結果 |
|---|---|
| TLS 1.2 で接続 | handshake が失敗する |
| client が鍵を示さない、または検証できない鍵を示す | handshake が失敗する。フレームを一つも読まない |
| ALPN が一致しない (版 1 を含む) | handshake が失敗する |
| early data を付けた接続 | early data を受理しない |
| 経路に TLS を終端する中継がある | 相互認証が成立せず、接続できない |
| `request`、`response`、`error`、`push` をそれぞれ送る | 送信した `body` が、種別ごとの配置で符号化した非圧縮の bytes 列と一致する |
| `length` が上限を超えるフレーム | `body` を読まずに接続を切る |
| `length` が 5 未満のフレーム | 接続を切る |
| 未知の `kind` | 接続を切る |
| 長さの field が残りの bytes 数を超える `request` | `TRANSPORT_MALFORMED`。接続は保つ |
| `params` が CBOR として読めない、または同じ key を二度持つ `request` | `TRANSPORT_MALFORMED`。接続は保つ |
| `params` に浮動小数点数、byte string、tag のどれかを含む `request` | `TRANSPORT_MALFORMED` |
| `params` の後ろに余りの bytes がある `request` | `TRANSPORT_MALFORMED` |
| 資格情報を検証できず、`params` が不正な CBOR である `request` | 契約の認証の error。`params` を解釈しない |
| `flags` の最下位以外の bit が立った `error` | client は `retryable` だけを読み、残りを読まない |
| client が知らない `code` の `error` | 成功として扱わない。`retryable` だけで再実行せず、操作の状態契約も確認する |
| 「例」の 36 bytes の `request` | `operation` `0x0101`、`contractVersion` 1、`params` の `projectId` が `demo` と読める |
| 提供していない `operation` | `TRANSPORT_OPERATION_UNKNOWN` |
| client が `push` を送る | server は接続を切る |
| 待っていない `requestId` の `push` が届く | client は捨てる。接続は保つ |
| `pending` で答えられた要求の `requestId` を、続きを待つ間に別の要求で使う | server は接続を切る |
| 同じ起動要求に対する択一例（Ready 確認済み） | 起動依頼と起動結果、準備確認の依頼と Ready の回答を含む全トレースを、`chainState` が `succeeded` の応答で一度だけ返す。`push` を送らない |
| 同じ起動要求に対する択一例（起動後、準備確認の回答を待つ間に規定時間に到達） | 起動依頼と起動結果、準備確認の依頼と未観測の res を含むそこまでの全トレースを、`chainState` が `pending` の応答で返す。Ready になったら、変わった単位と `succeeded` を `push` で一度送る |
| 二つの起点の要求が同じサービスを複数回呼び出し、内部の応答が逆順に返る | 各トレースは自分の要求に由来する全呼び出しについて req と対応する res の処理内容を正しく組にする。状態名だけの列は不合格 |
| 異なる接続で同じ `requestId` を使い、内部の応答が前後する | 各 res がその接続の req にだけ対応し、別の実行チェーンに混入しない |
| 内部の要求や応答に資格情報や下流専用の項目がある | 各呼び出しの対応を保ち、返却を許された処理内容だけを返す。資格情報、利用者の証明、未許可の項目、生のフレームを含めない |
| 一つの接続で二つの要求を出し、応答が逆の順に返る | `requestId` で対応できる |
| 有効な資格情報の要求の後に、`serviceAuthLength` が 0 の要求 | 後の要求を拒否する。前の検証結果を使い回さない |
| 応答の前に接続が切れた読取の要求 (チェーンの操作を除く) | 操作契約が許せば張り直した接続で要求ごとの検証を経て送り直せる |
| `ping` に `pong` が返らない | 接続を切って張り直す |
| サービスが Cernere とのセッションを張れていない | 利用者の要求を受け付けない |
| サービスと Cernere のセッションが切れる | そのサービスの利用者セッションが、サービス側と Cernere 側の両方ですべて失効する |
| セッションを張り直した後に、切れる前の利用者セッションで要求 | 拒否する。利用者は再認証する |
| 発行元のサービスのセッションが切れる前に発行された `subjectAuth` を、切れた後に受け取る | 受け手は Cernere に確かめて拒否する |
| 受け手自身の Cernere とのセッションが切れている間に、`subjectAuth` の付いた要求を受け取る | 拒否する。subject 無しへ読み替えない |

## 後続所有者

本書の transport を使う契約の当事者が、自分のサービスに実装を持つ。共通の実装をどこに置くか
(Portus など) は後続 task で決める。各 repository は着手前に Concordia の
`spec/feature/task-workflow.md` §2.1 (md 正本・本文のみ) 形式の task をその repository に新規保存する。
