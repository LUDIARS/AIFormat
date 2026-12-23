---
title: サービス共通操作契約
type: interface
service: aiformat
domain: service-protocol
status: planned
---

# サービス共通操作契約

Concordia (Cc) の運営エンジンと、機能を提供するサービスの間で使う 6 つの操作を定める。
Cc はサービスに機能の宣言を聞き、実行を頼み、状態と結果を読み、取消を頼む。サービスは実行の進み具合を
Cc に知らせる。要求と応答は[サービス間 transport](service-transport.md) で運び、HTTP に載せない。

本書は番号、メッセージの形、状態とエラーを定める設計の合意であり、当事者のサービスがつながることを示さない。
機能の宣言 (`catalog`) の文法、実行トレースの行の形、再発行と取消の出し直しの細則は、
[Concordia の共通 IF 案](https://github.com/LUDIARS/Concordia/blob/8a3c7c84c23d1dcb8f31e3f450f966ea4395e8d1/spec/design/ana-cc-neon-review/concordia-capability-protocol.ja.md)
の §3、§7、§9 にある。本書へ移すまで、そこを参照する。

操作の番号を機能ごとに増やさない。機能は `target.pin` の `service`、`subject`、`version` で指す。

## 操作

`contractVersion` は 1 とする。番号の正本は [README.md](README.md) の「番号の割り当て」である。

| 番号 | `operation` | 向き | 副作用 |
|---|---|---|---|
| `0x0301` | `Describe` | Cc → サービス | 無し |
| `0x0302` | `Execute` | Cc → サービス | 実行を受け付ける。機能の宣言が許す効果を起こし得る |
| `0x0303` | `GetStatus` | Cc → サービス | 無し |
| `0x0304` | `GetResult` | Cc → サービス | 無し |
| `0x0305` | `Cancel` | Cc → サービス | 取消の依頼を記録する |
| `0x0306` | `ReportEvent` | サービス → Cc | Cc が通知を保存する |

要求は client から server への一方向なので、`ReportEvent` にはサービスが client になる接続を別に張る。
その接続が無い間、サービスは通知を送信待ちに保ち、Cc は `GetStatus` で確かめる。

## メッセージ

`params` と応答は CBOR で運ぶ。本書は中身を JSON の表記で示す。`?` は省ける項目で、省くときは key ごと省き、
`null` を入れない。知らない key、欠けた必須の key、型の違いは `INVALID_ARGUMENT` で拒否する。

| 型 | 形 |
|---|---|
| Id | `[A-Za-z0-9][A-Za-z0-9._-]{0,95}` |
| Name | `[a-z][a-z0-9-]{0,47}` |
| Subject | Name をドットで 2〜4 節つないだもの |
| Version | 先頭に 0 を付けない `major.minor.patch`。各 0〜65535 で、major は 1 以上 |
| Hash | SHA-256 の小文字 hex 64 桁 |
| Time | UTC の `YYYY-MM-DDThh:mm:ss.sssZ` |
| Ms | 1〜86400000 の整数 |
| 整数 | 2^53 - 1 以下。`attempt` は 1〜8、`seq`・`revision`・`flowRev` は 1 以上 |

### 共通の部分

| 名前 | 項目 |
|---|---|
| Context | `tenant:Id, project:Id, chain:Id, call:Id, parentCall?:Id` |
| Pin | `service:Id, subject:Subject, version:Version, revision, declRev:Hash, contractVersion` |
| Target | `pin:Pin, kick:Id, attempt` |
| Origin | `by:"flow" または "session", root:Id, parent?:Id, run:Id, step:Id, flow:Name, flowRev` |
| Snapshot | `execution:Id, status, seq, observedAt:Time, effect, cancelPending:真偽, resultId?:Id` |
| Result | `id:Id, origin:{by:"kick",kick:Id}, attempt, status, startedAt:Time, finishedAt:Time, effect` と、下の終端ごとの項目 |
| EntityState | `of:Name, entity:Id, revision, state:Name` |
| Problem | `kind:Name, retryable:真偽, retryAfterMs?:Ms` |
| Fact | `subject:Subject, fields:map, entity?:EntityState` |

- `status` は `accepted`、`running`、`succeeded`、`failed`、`cancelled`、`timed_out`。後の 4 つを終端と呼ぶ。
- `effect` は `none`、`committed`、`partial`、`unknown`。
- `resultId` は終端のときだけ必須で、終端の `cancelPending` は `false` とする。
- Result は、`succeeded` なら `outcome:Name`・`refs:map`・`entities:EntityState[]`、`failed` なら `error:Problem`、
  `cancelled` なら `cancelId:Id` を必須とし、ほかの終端には付けない。
- `pin.contractVersion` はフレームの `contractVersion` と一致させる。
- `tenant` と `project` は申告であり、受け手は資格情報で確かめた範囲と一致するかを見る。

### 操作ごとの項目

`Describe` のほかは `ctx:Context` と `target:Target` を持つ。

| `operation` | 要求の項目 | 応答の `data` |
|---|---|---|
| `Describe` | `ctx, service:Id, wantedRev?:Hash` | `catalog:map, declRev:Hash` |
| `Execute` | `origin:Origin, idem:Id, inputHash:Hash, args:map, acceptBy:Time, deadline:Time, waitMs:Ms, approvalId?:Id, previousKick?:Id` | `snapshot, result?`。`result` は終端のときだけ必須 |
| `GetStatus` | `execution?:Id, minSeq?:0 以上の整数` | `snapshot` |
| `GetResult` | `execution?:Id, resultId?:Id` | `snapshot, result` |
| `Cancel` | `execution:Id, cancelId:Id, expectedSeq, validUntil:Time, reason:Name, approvalId?:Id` | `disposition, snapshot`。`disposition` は `requested`、`already-requested`、`already-terminal` |
| `ReportEvent` | `origin:{by:"kick",kick:Id}, eventId:Id, kind, snapshot, fact?:Fact, result?:Result` | `eventId, receipt, throughSeq:0 以上の整数`。`receipt` は `stored`、`duplicate`、`buffered`、`stale` |

- `acceptBy` は `deadline` 以下とする。`attempt` が 2 以上なら `previousKick` を必須とし、自分の `kick` を指さない。
- `ReportEvent` の `kind` は `accepted`、`running`、`cancel-requested`、`terminal` で、`snapshot` の状態と一致させる。
  `result` は `terminal` のときだけ必須とする。

成功応答は次の map 一つである。`trace` は [transport の実行トレースの規則](service-transport.md#受け手の扱い)に従う。
業務の失敗は `Result` で返し、要求そのものの拒否だけを `error` フレームで返す。

```json
{ "data": { "snapshot": {} }, "chainState": "running", "trace": [] }
```

## 同じ処理の識別

- 提供するサービスは `(tenant, project, 認証した依頼サービス, idem)` を一つの論理効果の鍵とし、
  `(その鍵, attempt)` と `kick` をそれぞれ一意にする。接続内の `requestId` を識別に使わない。
- `inputHash` は、`tenant`、`project`、依頼サービス、実行主体、`run`、`step`、`pin`、`args` の決定的 CBOR の SHA-256 とする。
  `kick`、`attempt`、時刻、通信の ID、資格情報は含めない。受け手は計算し直して照合する。
- 新しい試行は、前の試行が `failed`、`retryable` が真、`effect` が `none` と確かめられ、機能の宣言が許すときだけ、
  同じ `idem` と `inputHash` で `attempt` を 1 増やして出す。
- 応答を受け取れなかった `Execute` を送り直さない。`GetStatus` で確かめる。

## 状態と操作

実行の状態は提供するサービスが確定する。Ø は受付の記録が無いことを示す。

| 現在状態 | 操作・事前条件 | 処理と副作用 | 遷移先 | 応答・エラー | 再実行・復旧 |
|---|---|---|---|---|---|
| すべて | `Describe` | 無し | 変更なし | 宣言。`wantedRev` の版が無ければ `VERSION_UNSUPPORTED`、扱わない `service` なら `NOT_FOUND` | 可 |
| Ø | `Execute`。期限、宣言、権限、承認、前提が成り立つ | 受付、識別の予約、作業の予定を一つの transaction で保存する | `accepted`、またはそのまま終端 | `snapshot` | 同じ要求では保存した状態を返す |
| Ø | `Execute`。どれかが成り立たない | 無し | 変更なし | 下のエラー | 原因を直してから、新しい `kick` に `previousKick` を付けて出す |
| 受付済み | 同じ内容の `Execute` | 追加の実行をしない | 変更なし | 保存した `snapshot` | 可 |
| 受付済み | `idem` か `kick` が同じで内容が違う `Execute` | 無し | 変更なし | `IDEM_CONFLICT` | 不可。人が確かめる |
| Ø | `GetStatus`、`GetResult`、`Cancel` | 無し | 変更なし | `NOT_FOUND`。保持期間の後は `GONE` | 読取は可。未実行の証拠にしない |
| `accepted`、`running` | `GetStatus` | 無し | 変更なし | `snapshot`。`minSeq` に届かなければ `NOT_READY` | 可 |
| `accepted`、`running` | `GetResult` | 無し | 変更なし | `NOT_READY` | 可 |
| `accepted`、`running` | `Cancel`。取り消せる機能で、期限内、`expectedSeq` が一致 | 取消の依頼を記録し、`seq` を進める | `cancelPending` が真。停止を確かめたら `cancelled` | `requested`。同じ `cancelId` の二度目は `already-requested` | `GetStatus` で停止を確かめる |
| `accepted`、`running` | `Cancel`。上の条件に合わない | 無し | 変更なし | `STALE_CANCEL` か `CANCEL_UNSUPPORTED` | 状態を読み直してから決める |
| 終端 | `GetStatus`、`GetResult` | 無し | 変更なし。終端は変わらない | `snapshot` と不変の `result` | 可 |
| 終端 | `Cancel` | 無し | 変更なし | `already-terminal` | `GetResult` で結論を読む |
| Cc が頼んだ `kick` | `ReportEvent` | Cc が通知を保存してから応答する | Cc の観測を更新する | `stored`、`duplicate`、`buffered`、`stale` | 同じ `eventId` と内容なら可 |
| Cc が頼んでいない `kick`、対象の違い | `ReportEvent` | 無し | 変更なし | `ORIGIN_REJECTED` | 不可 |

切断や待ち時間の終了を、失敗や取消と判定しない。効果が分からない実行は再実行せず、対象を確かめる。

## エラー

番号の正本は [README.md](README.md) の「番号の割り当て」である。名前は契約の中の名前で、
ほかの契約に似た名前があっても番号で区別する。

| 番号 | `code` | `retryable` | 条件 |
|---|---|---|---|
| `0x0301` | `VERSION_UNSUPPORTED` | 0 | フレームの `contractVersion` に対応していない、または `wantedRev` の宣言を扱っていない |
| `0x0302` | `UNAUTHENTICATED` | 0 | 資格情報か利用者の証明が無い、検証できない、失効している |
| `0x0303` | `INVALID_ARGUMENT` | 0 | 型、必須、項目どうしの整合に反する |
| `0x0304` | `FORBIDDEN` | 0 | その主体に許していない操作か対象 |
| `0x0305` | `APPROVAL_REQUIRED` | 0 | 承認が要るのに無い、または対象や内容と合わない |
| `0x0306` | `ORIGIN_REJECTED` | 0 | 通知の出所が依頼と合わない |
| `0x0307` | `PIN_MISMATCH` | 0 | `pin` が提供している宣言と合わない |
| `0x0308` | `EXPIRED` | 0 | 初めて受け付ける `Execute` の `acceptBy` を過ぎた |
| `0x0309` | `IDEM_CONFLICT` | 0 | 同じ識別で内容が違う |
| `0x030a` | `EVENT_CONFLICT` | 0 | 同じ `eventId` か `seq` で内容が違う |
| `0x030b` | `NOT_FOUND` | 0 | 受付の記録が無い、または扱わない `service` |
| `0x030c` | `GONE` | 0 | 保持期間が終わった |
| `0x030d` | `STALE_CANCEL` | 0 | `expectedSeq` が古い、または `validUntil` を過ぎた |
| `0x030e` | `CANCEL_UNSUPPORTED` | 0 | 取り消せない機能 |
| `0x030f` | `PRECONDITION_FAILED` | 0 | 業務の前提か `resultId` が合わない |
| `0x0310` | `NOT_READY` | 1 | まだ終端でない、または `minSeq` に届いていない |
| `0x0311` | `BUSY` | 1 | 同時に受ける数の上限 |
| `0x0312` | `UNAVAILABLE` | 1 | 今は確かめられない。待っても変わらない内部の失敗では 0 で送る |

受け手は次の順に判定し、先に当たった error を返す。どの error も対象の状態を変えない。

| 順 | 判定 | error |
|---|---|---|
| 1 | フレームの固定長の部分と `operation` | `TRANSPORT_*` |
| 2 | フレームの `contractVersion` | `VERSION_UNSUPPORTED` |
| 3 | `serviceAuth` と `subjectAuth` の検証 | `UNAUTHENTICATED` |
| 4 | `params` の CBOR としての解釈、次に型と整合 | `TRANSPORT_MALFORMED`、`INVALID_ARGUMENT` |
| 5 | 主体の権限、承認、通知の出所 | `FORBIDDEN`、`APPROVAL_REQUIRED`、`ORIGIN_REJECTED` |
| 6 | 宣言、期限、識別の一致 | `PIN_MISMATCH`、`EXPIRED`、`IDEM_CONFLICT`、`EVENT_CONFLICT` |
| 7 | 対象の状態と前提 | `NOT_FOUND`、`GONE`、`STALE_CANCEL`、`CANCEL_UNSUPPORTED`、`PRECONDITION_FAILED`、`NOT_READY` |

- 受付済みの同じ `Execute` の照合は、期限、承認、業務の前提を見る前に行い、現在の権限だけを確かめて保存した状態を返す。
- `BUSY` と `UNAVAILABLE` は、判定を続けられなくなった所で返す。
- 認証の前に対象の有無を答えない。順 5 で拒否するときは、対象があるかどうかで応答を変えない。
- `retryable` が 1 でも `Execute` をそのまま送り直さず、先に `GetStatus` で確かめる。

## 互換

省ける項目と、`retryable` が 0 の `code` の追加は、当事者が両方対応してから使い始める。受け手は知らない key を拒否するので、
片方だけで足さない。項目の意味、必須、状態、番号の意味を変えるときは `contractVersion` を上げる。

## 未確定

- 承認 (`approvalId`) を、提供するサービスが独立に確かめる方法。決まるまで、承認の要る書込を開かない。
- 利用者の権限を各区間へ委ねる方法と、`serviceAuth` に入れる資格情報 ([transport の「未確定」](service-transport.md#未確定))。
- 冒頭で参照した細則を本書へ移すこと。
