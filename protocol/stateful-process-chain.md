---
title: ステートフルプロセスチェーン
type: interface
service: aiformat
domain: service-protocol
status: planned
---

# ステートフルプロセスチェーン

一つの要求から始まる仕事を、作業の単位に分けた木として扱い、単位ごとに状態と結果を返すプロトコルを定める。
呼ばれた側は、決めた時間内に終わらなければ `pending` で答え、残りは終わり次第 push で送る。
2026-12-25 の決定による。英語の識別子は `stateful-process-chain`、番号は `0x04` とする。

本書は設計の合意であり、どのサービスにも実装があることを示さない。運ぶ土台は
[サービス間 transport](service-transport.md)、API ごとの書き方は [FORMAT_API.md](../FORMAT_API.md) に置く。

## 用語

| 語 | 意味 |
|---|---|
| チェーン | 一つの起点の要求から始まる仕事の全体。`chain` で識別する |
| 単位 | 状態と結果を一つずつ持つ作業。「仕様を確認」「フラグメントを返す」など。`unit` で識別し、木の節になる |
| 根 | 一つの要求に対応する単位。呼ばれた側は、根の下に自分の単位を足す |
| 規定時間 (`waitMs`) | 要求の全体を受け取ってから応答を返すまでの、呼ばれた側の目標。API ごとに宣言する |
| 完了の期限 (`timeoutMs`) | 受け付けてから終端になるまでの上限。API ごとに宣言する |
| 終端 | それ以上変わらない状態 |

チェーンで答える操作を、本書では **チェーンの操作** と呼ぶ。どの操作がそうかは、その操作を持つ契約か
API の定義に書く。書いていない操作には、本書を適用しない。

## 木

- チェーンは、親を一つだけ持つ単位からなる木とする。輪と合流を作らない。
- **並列が既定である。** 同じ親を持つ単位は、並列に進めてよい。前の兄弟を待つ単位だけ、`after` にその兄弟を
  一つ書く。`after` に書けるのは、同じ親の、自分より番号の小さい単位に限る。
- 複数の単位が揃うのを待つときは、それらを一つの親の下にまとめ、次の単位がその親を `after` に書く。
- 子の数が実行中に決まるときは、決まった時点で単位を足す。終端の単位の下には足さない。
- 終端になった単位を書き換えない。やり直すことがある作業は、その作業を一つの単位とし、試行ごとに子を足す。
  作業の単位は、最後の試行の終わり方で決まる。試行の子は任意とし、前の試行の失敗を作業の失敗に数えない。
- 実際に同時に動かす数は、呼ばれた側が決める。並列に進めてよい単位を、順に動かしてもよい。

### 単位の識別

`unit` は、親の `unit` に `.` と、1 から始まる番号を足した文字列とする。根は `1` で、その 4 番目の子は `1.4`、
その 2 番目の子は `1.4.2` となる。番号は足した順に付け、使い回さない。親と深さは `unit` から分かるので、
別の項目に書かない。

ほかのサービスを呼ぶときは、呼び出しを一つの単位とし、その `unit` を `call` で渡す。呼ばれた側はそれを自分の根とし、
その下にだけ単位を足す。呼び出しの単位の下に足せるのは、呼ばれた側だけとする。呼び出しの結果を受けて自分の単位を
並べるときは、呼び出しの単位と自分の単位を、自分の親の下に置く。こうして、番号を相談しなくても、サービスをまたいで重ならない。

### 上限

| 対象 | 上限 | 超えるとき |
|---|---|---|
| 深さ | 8 (`unit` の番号の数。根が 1) | 渡された `call` の下に必ず作る単位が収まらなければ `CHAIN_LIMIT_EXCEEDED` で拒否する |
| 一つのチェーンの単位の数 | 256 (サービスをまたいだ合計) | 必ず作る単位が収まらなければ `CHAIN_LIMIT_EXCEEDED` で拒否する。実行中に決まる分は、足さずに、親を `failed` (`error.kind` は `unit-limit`) にする |
| 一つの親の子の数 | 999 (番号の桁) | 全体の上限が先に効く |

呼び出し元は、呼ばれた側に使わせてよい数を `unitLimit` で渡す。この数は `call` の単位自身を含む。複数を呼ぶときは、
渡した数の合計が自分の残りを超えないようにする。
件数の多い仕事は、一件ずつを単位にせず、まとまりごとの単位にして件数を結果に書く。

## メッセージ

[サービス間 transport の CBOR の規則](service-transport.md#cbor-の規則)に従い、本書は中身を JSON の表記で示す。
`?` は省ける項目で、省くときは key ごと省く。`Id`、`Name`、`Time`、`Ms` は
[サービス共通操作契約の型](service-operations.md#メッセージ)と同じ。知らない key、欠けた必須の key、型の違いは拒否する。

| 型 | 形 |
|---|---|
| UnitId | `1(\.[1-9][0-9]{0,2}){0,7}` |
| ChainContext | `chain:Id, call:UnitId, unitLimit:1〜256 の整数, waitMs?:Ms, deadline?:Time` |
| Envelope | `chain:Id, call:UnitId, seq:1 以上の整数, chainState, data?:map, trace:Unit[]` |
| Unit | `unit:UnitId, name:Name, key?:Id, after?:UnitId, status, seq:1 以上の整数, startedAt?:Time, finishedAt?:Time, effect?, result?:map, error?:Problem, req?:Req, res?:Res` |
| Problem | `kind:Name, retryable:真偽, retryAfterMs?:Ms` |
| Req | `to:サービスコード, operation:文字列, input:map` |
| Res | `observed:真偽, code?:整数` |

### 要求

チェーンの操作の `params` は、`ctx` に ChainContext を持つ。残りの項目は、その操作の契約が定める。

- 起点の呼び出し元は、新しい `chain` を作る。一度だけ呼ぶなら `call` を `1` にする。複数の呼び出しをするか、
  やり直すことがあるなら、`1` を起点自身の根とし、呼び出しごとに `1.1`、`1.2` のように渡す。
- `waitMs` は、宣言より短く答えてほしいときに渡す。呼ばれた側は、宣言と短い方を使う。
- `deadline` は、宣言した `timeoutMs` より早く終えてほしいときに渡す。呼ばれた側は早い方を使う。
  子に渡す `deadline` は、結果が戻る分だけ自分の期限より早くする。既定では 1 秒早くする。
  受け付けた時点で過ぎている `deadline` は `CHAIN_INVALID_ARGUMENT` で拒否する。

### 封筒

チェーンの操作の応答と push は、同じ Envelope を運ぶ。

| 項目 | 内容 |
|---|---|
| `call` | この封筒の根。要求の `ctx.call` と同じ |
| `seq` | この根の下で単位の行が一つ変わるたびに 1 増える番号。行には、その行が最後に変わった番号を書く。封筒の `seq` は、その番号以下の変化をすべて送り終えたことを示す |
| `chainState` | 根の状態。終端でない間は `pending`。終端なら `succeeded`、`failed`、`cancelled`、`timed_out` のどれか |
| `data` | 根の結果。`succeeded` では必須。ほかの状態で入れるかどうかは、操作の契約が定める |
| `trace` | 単位の並び。操作の応答では、その時点の全単位。push では、前の封筒から変わった単位だけ。`ReadChain` の応答では、`afterSeq` の後に変わった単位だけ |

`trace` は `seq` の小さい順に並べる。一行が一つの単位の現在の姿である。
出来事の記録ではないので、受け手は同じ `unit` の行を新しい行で置き換える。

- `name` は API の定義で宣言した名前。並列の単位を見分ける対象 (シーンの ID など) は `key` に入れる。
- `result` は、その単位の自分の分が終わった時点で入れる。子が残っていても入れてよい。一度入れたら変えない。
  根の結果は `data` に入れ、根の行には書かない。
- `error` は `failed` で必須とし、ほかの状態には付けない。
- `effect` は `failed`、`cancelled`、`timed_out` で必須とし、残った副作用を `none`、`committed`、`partial`、
  `unknown` で示す。
- ほかのサービスを呼ぶ単位は、`req` に相手、操作、依頼の内容を、`res` に応答を観測したかどうかを書く。
  応答をまだ受け取っていなければ `observed` を `false` とし、`status` は最後に確かめた状態のままにする。相手が
  error フレームで拒否したら、`status` を `failed`、`error.kind` を `refused` とし、`res.code` に番号を入れる。
- 呼び出しの単位の行は、呼ぶ側が自分の木の行として書く。`name`、`after`、`req`、`res` は呼ぶ側のもの、`status`、
  `error`、`effect` は相手の根の行から、`result` は相手の `data` から写す。相手がその下に足した行も写し、`seq` は
  どちらも自分の根の番号で付け直す。
- `trace` に書いてよい内容は [transport の実行トレースの規則](service-transport.md#受け手の扱い)に従う。

## 単位の状態

状態は、その単位を実行するサービスが確定する。

| `status` | 意味 | 封筒の根では |
|---|---|---|
| `accepted` | 受け付けた。まだ始めていない | `pending` |
| `running` | 動いている。自分の分は終わり、子を待っている間も含む | `pending` |
| `succeeded` | 成功した。子がすべて終端である | `succeeded` |
| `failed` | 目的を果たせずに終わった | `failed` |
| `cancelled` | 取消によって止まったことを確かめた | `cancelled` |
| `timed_out` | 完了の期限で打ち切った。止まったことを確かめられなければ `effect` を `unknown` とする | `timed_out` |
| `skipped` | 前の単位の失敗や取消のため、始めなかった。副作用は無い | 使わない |

- `accepted` → `running` → 終端の順に進む。`accepted` から直接、終端になってもよい。`skipped` へは `accepted` からだけ進む。
- 終端は変わらない。
- 親は、子がすべて終端になるまで終端にならない。
- **終わりの判定は、根の `chainState` だけで行う。** `pending` でなければ、すべての単位が終わっている。
  受け手が単位を数えて判定しない。

`pending` は「まだ確定していない」という答えであり、失敗ではない。切断、規定時間の経過、push が来ないことを、
失敗や取消と判定しない。

### 子の終わり方と親

単位が必須か任意かを、API の定義に書く。書いていない単位は必須とする。

| 子の終端 | `after` で待つ兄弟 | 並列に動いている兄弟 | 親 |
|---|---|---|---|
| `succeeded` | 始める | そのまま | 子がすべて終われば、自分の結果で決める |
| 必須の子が `failed` か `timed_out` | `skipped` にする | 最後まで進める | 子がすべて終わったら `failed`。`error.kind` は `child-failed` |
| 任意の子が `failed` か `timed_out` | 始める | そのまま | 失敗した子の行を残したまま、続ける |
| 根の取消によらずに `cancelled` | `failed` と同じ | `failed` と同じ | `failed` と同じ |
| `skipped` | `skipped` にする | そのまま | 元になった失敗か取消に従う |

- 一つの失敗で並列の兄弟も止めたい API は、定義に「失敗したら兄弟も止める」と書く。止め方は取消と同じ。
- 親が失敗しても、終わった単位の `result` は消さない。

### 取消

取消は、根から下へ伝える。始めていない単位は `skipped` にし、動いている単位には取消を伝え、ほかのサービスを呼んでいる
単位では相手にも取消を送る。すべての子が終端になったら、根を終端にする。

- 取消が届く前に終わった単位は、その終端のままにする。
- 取消によって止まれば `cancelled`、取消と競合して先に終われば、その結果を根の状態とする。
- 止まったことを確かめられない単位は、完了の期限まで `running` のままにする。
- すべての必須の単位が成功していれば根は `succeeded`、そうでなく、取消のために止めたか始めなかった単位があれば
  `cancelled` とする。

### 完了の期限

期限の時点で終端でない単位は、始めていなければ `skipped`、始めていれば `timed_out` とし、根も `timed_out` にする。
動いている処理には取消を伝えるが、止まったことの確認を待って `pending` を延ばさない。期限の後に分かったことは、
封筒を書き換えず、呼ばれた側の記録にだけ残す。

## 規定時間と pending

- チェーンの操作を提供するサービスは、`waitMs` と `timeoutMs` を操作ごとに宣言する。`waitMs` は既定を 1000、
  上限を 10000 とする。`timeoutMs` に既定は無い。
- `waitMs` は最善の努力の目標である。超えたこと自体はエラーではない。
- 規定時間内に根が終端になれば、その封筒で答えて終わる。ならなければ、その時点の封筒を `pending` で返し、仕事を続ける。
  長くかかると分かっていれば、規定時間を待たずに `pending` で答えてよい。
- 受付の記録、または受付と同じ時点の拒否が済むまで、`pending` で答えない。
- 呼び出し元の通信の待ちは、`waitMs` に通信の分を足した長さとする。待っても応答が無ければ、結果は不明として
  `ReadChain` で確かめる。
- 自分がまだ答えていない間は、子の呼び出しに、自分の残りの規定時間を超える `waitMs` を渡さない。`pending` で答えた後は、
  `waitMs` を省いて相手の宣言に任せる。
- 子が `pending` で答えたら、子の push を受けて自分の木を進める。
- `timeoutMs` (`deadline` を渡したらその時刻) に通信の分を足しても終端が届かなければ、`ReadChain` で確かめる。

## push

`pending` で答えた要求の続きは、[transport の `push` フレーム](service-transport.md#push)で送る。

- **届け先は、要求を受け取った接続とする。** 接続の相手は TLS の相互認証で分かっているので、届け先を要求に
  書かせない。`requestId` は、`pending` で答えた要求の番号を使う。
- `requestId` をいつ使い回せるかは、[transport の `push`](service-transport.md#push) に従う。
- 送るのは、単位が終端になったとき、`result` が入ったとき、根が終端になったときとする。これらは待たずに送る。
  開始や追加だけの変化は、まとめてよいが 1 秒より遅らせない。
- 一つの根の封筒は、`seq` の小さい順に送る。異なる根の間の順は決めない。
- 送りきれない間は、同じ単位の古い行を捨て、最新の行だけを送ってよい。行は現在の姿なので、内容は欠けない。
- 一つのフレームに収まらないときは、`seq` の小さい行から分けて複数の封筒で送り、それぞれの `seq` は、入れた最後の行の
  番号とする。根の行は最後に終端になるので、最後の封筒でだけ `chainState` が終端になる。
  応答が収まらないときは `pending` で答え、残りを push で送る。一つの単位の結果が単独で収まらない契約は、
  結果を頁に分けるか、参照を返す形にする。
- push に受領の応答は無い。受け手が確かめられるのは、最後に受け取った `seq` である。

受け手は、`seq` が適用済みの番号以下の push と、待っていない `requestId` の push、`chain` か `call` が要求と違う push を
捨てる。接続は保つ。要求への応答は、`seq` が進んでいなくても捨てない。

### 接続が切れたとき

- 切断は仕事を止めない。呼ばれた側は続け、完了の期限か取消で終える。
- 呼び出し元は、接続を張り直し、待っているチェーンごとに `ReadChain` を、最後に受け取った `seq` を `afterSeq` に
  入れて送る。応答が `pending` なら、その要求が新しい届け先になる。
- 届け先は、一つの根に一つだけとする。呼ばれた側が最後に受理した要求 (元の要求、同じ識別の要求、`ReadChain`) とし、
  前の届け先へは送らない。移った後に前の要求へ `pending` を返しても、届け先は戻らない。
- 呼ばれた側は、終端になってから `retainMs` の間、封筒の全体を保持する。既定は 3600000 (1 時間) とする。
- 応答を一つも受け取れなかった要求も、呼び出し元が付けた `chain` と `call` で `ReadChain` できる。

### 呼ばれた側が再起動したとき

再起動後も残るかどうか (`durable`) を、操作ごとに宣言する。

| `durable` | 再起動の後 | 呼び出し元の扱い |
|---|---|---|
| `true` | 封筒を送る前に、その `seq` までの単位を保存しておく。再起動の後も、送った番号より小さい番号を付けない。続きを進めるか、`failed` (`error.kind` は `interrupted`) で終える | `ReadChain` の結果に従う |
| `false` | 記録が消え、`ReadChain` に `CHAIN_NOT_FOUND` を返す | 結果は不明。副作用の無い操作だけ、新しい `chain` でやり直してよい。副作用のある操作は、対象を確かめてから決める |
| `status-only` | 識別と、単位の状態だけが残る。終端だったものには `CHAIN_GONE` を返す。途中だったものは、根を `failed` (`error.kind` は `interrupted`) で終え、`trace` に根の行だけを入れ、`data` を省いた封筒で答える | 同じ仕事が二度動くことは無い。結果は失われたので、対象を確かめてから決める |

副作用のある操作は `durable` を `true` とする。次の二つだけを例外とし、API の定義に理由を書く。

- **残してはいけない値を返す操作は `status-only` とする。** 秘密の値、利用者のコマンドとその出力などがこれに当たる。`result`、`data`、`req.input` を、
  保存にも記録にも書かない。保存するのは、識別、要求の hash、単位の番号と名前と状態、終わった時刻、`effect` とする。
  封筒を送る前に保存することは `true` と同じとする。`key` に秘密の値を入れない。`retainMs` は、受け取り直しに要る長さまで短くする。
- **呼ばれた側が再起動せず、終わるときに結果を待つ相手も一緒に終わるものは `false` でよい。** 一回の仕事のために起動した子プロセスや、
  付き添いのプロセスがこれに当たる。

`status-only` で途中だった根の `effect` は、保存した単位の状態から決め、分からなければ `unknown` とする。この封筒の `seq` は `afterSeq` に使わない。

## 同じ要求の識別

呼ばれた側は、`(認証した呼び出し元のサービス, chain, call)` を一つの受付とし、`requestId` で見分けない。

- 同じ識別で、操作、版、`ctx` を除く `params`、利用者が同じ要求が来たら、新しく実行せず、今の封筒で答える。
  どれかが違えば `CHAIN_CONFLICT` で拒否する。契約が `ctx` の外に置いた待ち方の項目 (`waitMs` など) は比べない。
- 受付の前に拒否した要求は記録が無いので、原因を直すか時間を置いてから、同じ `chain` と `call` で出し直してよい。
- 封筒を捨てた後も、識別の記録だけは終端から 24 時間残す。その間は `CHAIN_GONE` を返し、同じ識別の要求を実行しない。
- `ReadChain` が `CHAIN_NOT_FOUND` を返したとき、同じ識別で要求を出し直してよいのは、`durable` が `true` か `status-only` で、
  出してから `retainMs` を過ぎていない場合だけとする。
- 契約が自分の識別 (`idem` など) を持つ場合は、それも満たす。

## 操作

`contractVersion` は 1 とする。番号の正本は [README.md](README.md) の「番号の割り当て」である。

| 番号 | `operation` | 要求 | 応答 | 副作用 |
|---|---|---|---|---|
| `0x0401` | `ReadChain` | `chain:Id, call:UnitId, afterSeq:0 以上の整数` | Envelope。`trace` は `seq` が `afterSeq` より大きい単位 | push の届け先をこの要求へ移す |
| `0x0402` | `CancelChain` | `chain:Id, call:UnitId, cancelId:Id, reason:Name` | `disposition, chainState, seq` | 取消の依頼を記録する |

- `ReadChain` は待たずに答える。
- 取消の依頼が一つ記録された後は、違う `cancelId` でも `already-requested` を返す。
- `disposition` は `requested`、`already-requested`、`already-terminal`。止まったことは、続く push か `ReadChain` で確かめる。
- 取り消せるかどうか (`cancel`) は、操作ごとに `none` か `cooperative` で宣言する。契約が自分の取消の操作を持つとき
  (サービス共通操作契約の `Cancel`) はそれを使い、`CancelChain` は `CHAIN_CANCEL_UNSUPPORTED` で拒否する。

## 認証と認可

- `ReadChain` と `CancelChain` も、要求ごとに `serviceAuth` を検証する。始めたサービスと違えば `CHAIN_NOT_FOUND` と答え、
  チェーンの有無を示さない。利用者のいるチェーンでは、同じ利用者の有効な `subjectAuth` を必須とする。
- push は要求ではないので、資格情報を運ばない。送る側は、送る直前に、接続の相手が始めたサービスであることと、
  利用者の証明が失効していないことを確かめる。確かめられなければ送らない。
- 利用者の証明が失効したら、または送る側の [Cernere との常時セッション](service-transport.md#cernere-との常時セッション)が
  切れたら、その利用者の権限を使う新しい単位を始めず、動いている単位に取消を伝える。根は `failed`
  (`error.kind` は `subject-revoked`) で終える。セッションを張り直しても、再開しない。
- その終わりは、`trace` に根の行だけを入れ、`data` を省いた封筒で知らせる。利用者の情報を含まないので、利用者の証明を
  確かめずに送ってよい。この封筒の `seq` は `afterSeq` に使わない。それより詳しい内容は、同じ利用者が再認証してから、
  その前に受け取った `seq` を入れた `ReadChain` で読む。
- 単位の `result`、`req`、`error` には、起点の呼び出し元に見せてよい内容だけを入れる。間に立つサービスは、
  下から受け取った行をそのまま流さず、自分の呼び出し元に許した項目だけにする。

## 状態と操作

実行の状態は呼ばれた側が確定する。Ø は受付の記録が無いことを示す。

| 現在状態 | 操作・事前条件 | 処理と副作用 | 遷移先 | 応答・エラー | 再実行・復旧 |
|---|---|---|---|---|---|
| Ø | チェーンの操作。認可と前提が成り立つ | 受付を記録し、根を作って始める | `accepted` か `running`、または終端 | 規定時間内なら終端の封筒、過ぎれば `pending` の封筒 | 同じ識別の要求は今の封筒を返す |
| Ø | チェーンの操作。どれかが成り立たない | 無し | 変更なし | その契約のエラー、または下のエラー | 原因を直し、同じ識別で出し直してよい |
| 受付済み | 同じ識別、同じ内容の要求 | 追加の実行をしない。届け先をこの要求へ移す | 変更なし | 今の封筒 | 可 |
| 受付済み | 同じ識別、違う内容の要求 | 無し | 変更なし | `CHAIN_CONFLICT` | 不可 |
| `accepted`、`running` | 単位が変わる | `seq` を増やし、届け先があれば push を送る | 単位の状態に従う | push の封筒 | 届かなければ `ReadChain` |
| `accepted`、`running` | `ReadChain` | 届け先をこの要求へ移す | 変更なし | `pending` の封筒 | 可 |
| 終端 | `ReadChain` | 無し | 変更なし | 終端の封筒。一つのフレームに収まらなければ `pending` で答え、残りを push で送る | 可 |
| `accepted`、`running` | `CancelChain`。取り消せる | 取消を記録し、下へ伝える | 止まったことを確かめたら終端 | `requested`。同じ `cancelId` の二度目は `already-requested` | `ReadChain` で確かめる |
| `accepted`、`running` | `CancelChain`。取り消せない | 無し | 変更なし | `CHAIN_CANCEL_UNSUPPORTED` | 終端を待つ |
| 終端 | `CancelChain` | 無し | 変更なし | `already-terminal` | 不要 |
| Ø | `ReadChain`、`CancelChain` | 無し | 変更なし | `CHAIN_NOT_FOUND` | 「再起動したとき」に従う |
| 保持の終了 (識別の記録だけが残る) | 同じ識別の要求、`ReadChain`、`CancelChain` | 無し | 変更なし | `CHAIN_GONE` | 不可。対象を確かめる |
| `accepted`、`running` | 完了の期限を過ぎる | 「完了の期限」に従って打ち切る | `timed_out` | push の封筒 | `effect` を見て決める |
| `accepted`、`running` | 利用者の証明の失効、Cernere とのセッションの切断 | 新しい単位を始めず、取消を伝える | `failed` (`subject-revoked`) | 根の行だけの封筒 | 再認証し、新しい `chain` で出す |
| `accepted`、`running` | 呼ばれた側の再起動 | 「再起動したとき」に従う | `durable` が `true` なら続けるか `failed` (`interrupted`)、`status-only` なら `failed` (`interrupted`)、`false` なら Ø | 接続が切れる | `ReadChain` で確かめる |
| 終端 (`status-only`) | 呼ばれた側の再起動 | 値を捨てる | 保持の終了 | 接続が切れる | 対象を確かめる |

単位の更新、取消の受付、終端の確定が競合したら、呼ばれた側が一つの根について順に並べ、先に確定した終端を残す。

## エラー

要求そのものを拒否するときだけ `error` フレームで返す。受け付けた後の失敗は、封筒の `failed` で返す。
どの error も、対象の状態を変えない。

| 番号 | `code` | `retryable` | 条件 |
|---|---|---|---|
| `0x0401` | `CHAIN_VERSION_UNSUPPORTED` | 0 | 本契約の `contractVersion` に対応していない |
| `0x0402` | `CHAIN_UNAUTHENTICATED` | 0 | 資格情報か利用者の証明が無い、検証できない、失効している |
| `0x0403` | `CHAIN_INVALID_ARGUMENT` | 0 | `ctx` か、本契約の要求の項目が、型、必須、値域に反する |
| `0x0404` | `CHAIN_FORBIDDEN` | 0 | その主体に許していない |
| `0x0405` | `CHAIN_CONFLICT` | 0 | 同じ識別で内容が違う |
| `0x0406` | `CHAIN_LIMIT_EXCEEDED` | 0 | 必ず作る単位が、深さか `unitLimit` に収まらない |
| `0x0407` | `CHAIN_NOT_FOUND` | 0 | 受付の記録が無い、または始めたサービスや利用者と違う |
| `0x0408` | `CHAIN_GONE` | 0 | 保持の時間が終わった、または `status-only` の結果が再起動で失われた |
| `0x0409` | `CHAIN_CANCEL_UNSUPPORTED` | 0 | 取り消せない操作、または契約が自分の取消を持つ |
| `0x040a` | `CHAIN_BUSY` | 1 | 同時に進めるチェーンの数の上限 |
| `0x040b` | `CHAIN_UNAVAILABLE` | 1 | 今は確かめられない |

- 判定は、フレーム、版、資格情報、CBOR、`ctx` と項目の型、権限、識別の一致、深さと数、対象の状態の順とし、先に当たった
  error を返す。`CHAIN_BUSY` と `CHAIN_UNAVAILABLE` は、続けられなくなった所で返す。
- チェーンの操作では、認証と認可の error は、その操作の契約のものを返す。`ctx`、識別、深さと数の error は本書のものを
  返す。契約に同じ意味の code があれば、そちらを使う。
- どの契約でも使う `error.kind` は `child-failed`、`unit-limit`、`interrupted`、`subject-revoked`、`refused` とする。
  残りは、API の定義で宣言する。
- LLM を使う単位の失敗は、次の名前を使う。時間切れは `timed_out`、取消は `cancelled` とし、ここに入れない。

| `error.kind` | 意味 | `retryable` |
|---|---|---|
| `llm-unavailable` | 起動できない、つながらない、利用枠が無い。答えを一つも受け取っていない | 真。設定の誤りのように、待っても直らないと分かっていれば偽 |
| `llm-failed` | 始まった後で、答えを出し切らずに終わった | 真 |
| `llm-bad-output` | 答えは出たが、空か、決めた形として読めない。その文を結果や `error` に入れない | 真 |

## 例

「仕様を確認」→「フラグメントを返す」→「体系を返す」→「シーングラフを返す」→「シーンの詳細を返す」× 5 の例である。
初めの 4 つは順に進み、詳細の 5 つはシーングラフの下で並列に進む。操作の名前と値は、例のための仮のものとする。

```text
1  scene-structure                       根
├─ 1.1  spec-check                       仕様を確認
├─ 1.2  fragments      after 1.1         フラグメントを返す
├─ 1.3  structure      after 1.2         体系を返す
└─ 1.4  scene-graph    after 1.3         シーングラフを返す
        ├─ 1.4.1  scene-detail  key=s1   ┐
        ├─ 1.4.2  scene-detail  key=s2   │
        ├─ 1.4.3  scene-detail  key=s3   │ シーンの詳細を返す (並列)
        ├─ 1.4.4  scene-detail  key=s4   │
        └─ 1.4.5  scene-detail  key=s5   ┘
```

| 時刻 | 向き | フレーム | 封筒の `seq` | 内容 |
|---|---|---|---|---|
| 0 ms | 呼び出し元 → | `request` 12 | | `ctx` は `{ "chain": "c-81", "call": "1", "unitLimit": 256 }` |
| 1000 ms | ← 呼ばれた側 | `response` 12 | 9 | `pending`。1.1 と 1.2 は終わり、1.3 は実行中、1.4 は未着手 |
| 2400 ms | ← 呼ばれた側 | `push` 12 | 11 | 体系の結果。1.4 が始まる |
| 2900 ms | ← 呼ばれた側 | `push` 12 | 17 | シーングラフの結果と、詳細の 5 単位。1.4 は子を待つ |
| 3300 ms | ← 呼ばれた側 | `push` 12 | 19 | s2 と s5 の詳細 |
| 4100 ms | ← 呼ばれた側 | `push` 12 | 24 | s1、s3、s4 の詳細。1.4 と根が終端になる |

1000 ms の応答:

```json
{
  "chain": "c-81", "call": "1", "seq": 9, "chainState": "pending",
  "trace": [
    { "unit": "1", "name": "scene-structure", "status": "running", "seq": 1 },
    { "unit": "1.4", "name": "scene-graph", "after": "1.3", "status": "accepted", "seq": 5 },
    { "unit": "1.1", "name": "spec-check", "status": "succeeded", "seq": 6, "result": { "specs": 12 } },
    { "unit": "1.2", "name": "fragments", "after": "1.1", "status": "succeeded", "seq": 8,
      "result": { "fragments": ["f1", "f2"] } },
    { "unit": "1.3", "name": "structure", "after": "1.2", "status": "running", "seq": 9 }
  ]
}
```

2900 ms の push。シーングラフは結果を返したが、子が残っているので `running` のままになる。

```json
{
  "chain": "c-81", "call": "1", "seq": 17, "chainState": "pending",
  "trace": [
    { "unit": "1.4", "name": "scene-graph", "after": "1.3", "status": "running", "seq": 12,
      "result": { "scenes": ["s1", "s2", "s3", "s4", "s5"] } },
    { "unit": "1.4.1", "name": "scene-detail", "key": "s1", "status": "running", "seq": 13 },
    { "unit": "1.4.2", "name": "scene-detail", "key": "s2", "status": "running", "seq": 14 },
    { "unit": "1.4.3", "name": "scene-detail", "key": "s3", "status": "running", "seq": 15 },
    { "unit": "1.4.4", "name": "scene-detail", "key": "s4", "status": "running", "seq": 16 },
    { "unit": "1.4.5", "name": "scene-detail", "key": "s5", "status": "running", "seq": 17 }
  ]
}
```

4100 ms の push。これが最後の封筒で、`requestId` 12 はこの後に使い回せる。

```json
{
  "chain": "c-81", "call": "1", "seq": 24, "chainState": "succeeded",
  "data": { "scenes": 5 },
  "trace": [
    { "unit": "1.4.1", "name": "scene-detail", "key": "s1", "status": "succeeded", "seq": 20, "result": { "title": "入口" } },
    { "unit": "1.4.3", "name": "scene-detail", "key": "s3", "status": "succeeded", "seq": 21, "result": { "title": "広間" } },
    { "unit": "1.4.4", "name": "scene-detail", "key": "s4", "status": "succeeded", "seq": 22, "result": { "title": "出口" } },
    { "unit": "1.4", "name": "scene-graph", "after": "1.3", "status": "succeeded", "seq": 23,
      "result": { "scenes": ["s1", "s2", "s3", "s4", "s5"] } },
    { "unit": "1", "name": "scene-structure", "status": "succeeded", "seq": 24 }
  ]
}
```

2900 ms の後に接続が切れたら、呼び出し元は張り直した接続で `ReadChain` に `afterSeq` 17 を入れて送り、18 番以降を受け取る。

## 互換

- チェーンの操作を持つ契約は、使う本書の版を自分の本文に書く。書いていなければ版 1 とする。本書の版が上がったら、
  その契約も自分の `contractVersion` を上げて移る。封筒の版は、要求のフレームの `contractVersion` から決まる。
- 省ける項目と `retryable` が 0 の `code` の追加は、当事者が両方対応してから使い始める。受け手は知らない key を拒否する。
- 項目の意味、必須、`status` と `chainState` の値、番号の意味を変えるときは `contractVersion` を上げる。
- API が単位の `name` と `result` の項目を変えるときは、その API の版の規則に従う。`unit` の番号は、呼び出し元が
  前もって当てにしてよい値ではない。単位は `name` と `key` で見分ける。

## 採らなかった案

| 案 | 採らなかった理由 |
|---|---|
| 呼ばれた側が、呼び出し元へ別の接続を張って知らせる | 呼び出し元のすべてに待受と登録が要る。CLI のように待ち受けない呼び出し元へ届かない。応答と通知の順が決まらない |
| push に受領の応答を求め、届くまで送り直す | すべてのサービスに送信待ちの台帳が要る。`seq` と `ReadChain` で、切断の後に欠けを埋められる |
| 呼び出し元が `ReadChain` を繰り返して待つ | 終わりに気付くのが遅れ、待っている間も要求が続く |
| 合流を許す有向グラフ | 上限、取消、失敗の伝わり方が親子で決まらない。合流は、親を一つ挟めば木で書ける |
| `pending` を単位の状態の一つにする | 未着手と実行中を区別できなくなる。`pending` は答えの状態とし、単位の状態は既存の語を使う |

## 未確定

- **既存の API と、browser からの経路をどこまで本書に載せるか。** [transport の対象](service-transport.md#対象)は、
  どちらも対象外のままである。範囲は人間が決める。封筒は運ぶ経路に依存しないので、HTTP の応答と WebSocket に JSON で載せる
  こともできる。決まるまで、transport 以外の経路に独自の載せ方を作らない。
- **CLI の子プロセスとの間の運び方。** 標準入出力の形は、範囲と合わせて決める。
- **共通の実装の置き場所。** [transport の後続所有者](service-transport.md#後続所有者)の決定に合わせる。
- 認証の方式は、[transport の「未確定」](service-transport.md#未確定)に従う。

## 受け入れケース

以下は後続実装で実行するケースであり、本書の追加では実行しない。

| 入力・状況 | 期待結果 |
|---|---|
| 規定時間内に根が終端になる | 終端の封筒を `response` で一度返す。push を送らない |
| 規定時間を過ぎる | `pending` の封筒を返し、仕事を続け、終端の封筒を push で送る |
| 「例」のチェーン | 1.4 の `result` を、1.4.1〜1.4.5 の終端より先に受け取れる。根の終端は、全単位の終端の後 |
| 並列の 5 単位が逆の順に終わる | 終わった順に届き、`key` で見分けられる |
| 必須の単位が失敗する | `after` で待つ単位は `skipped`、動いている兄弟は最後まで進み、根は `failed`。終わった単位の `result` は残る |
| 任意の `scene-detail` が一つ失敗する | 根は `succeeded`。失敗した行と `error` が残る |
| `after` に、番号の大きい兄弟や、別の親の単位を書いた定義 | 定義の誤りとして実装しない |
| 深さ 8 の `call` を渡し、呼ばれた側の木が 2 段ある | `CHAIN_LIMIT_EXCEEDED` |
| 実行中に、単位の数が `unitLimit` に達する | 足さず、親は `unit-limit` で `failed` |
| push の途中で切断し、`ReadChain` に `afterSeq` を入れて送る | 欠けた行がすべて届き、以後の push は新しい接続に届く。古い接続へは送らない |
| 応答を受け取る前に切断する | 同じ `chain` と `call` の `ReadChain` で、今の封筒を読める |
| 同じ識別で同じ要求を二度送る | 実行は一度だけ。二度目は今の封筒を返す |
| 同じ識別で違う `params` を送る | `CHAIN_CONFLICT` |
| 別のサービスが、知っている `chain` を `ReadChain` する | `CHAIN_NOT_FOUND`。存在しない `chain` と見分けられない |
| 取消の後、一つの子の停止を確かめられない | 根は期限まで `pending`。期限の時点で `timed_out`、その子の `effect` は `unknown` |
| 期限の時点で、呼び出した相手の終わりを確かめられない | 期限を延ばさず `timed_out` の封筒を送る |
| 封筒が三つのフレームに分かれ、二つ目の後で切断する | 二つ目の `seq` を `afterSeq` に入れて、残りと終端を受け取れる |
| 元の要求の応答より先に、`ReadChain` を同じ接続で受理する | 続きは `ReadChain` の `requestId` にだけ届く |
| 一度目の試行が失敗し、二度目が成功する | 作業の単位は `succeeded`。それを `after` で待つ単位が始まる |
| 取消が届く前に根が終わる | `already-terminal`。終端は変わらない |
| 実行中に利用者の証明が失効する | 以後の結果を送らない。根の行だけの封筒で `subject-revoked` を知らせる。ほかの行は、再認証しないと読めない |
| `durable` が `false` の操作の途中で、呼ばれた側が再起動する | `CHAIN_NOT_FOUND`。呼び出し元は失敗とも成功とも記録しない |
| 受け手が読むのが遅く、送信待ちが溜まる | 古い行を最新の行に置き換える。最後に受け取った全体は、保持している封筒と一致する |
| 三つのサービスをまたぐチェーン | `unit` が重ならず、深さと数の上限が合計に効く。間のサービスが許していない項目は、起点に届かない |

## 現物との差

2026-12-25 に確かめた。ステートフルプロセスチェーンを実装しているサービスは無い。

| 当事者 | 今の実装 | 差 |
|---|---|---|
| Concordia (`native/src/ana/wire`、[728d1bb](https://github.com/LUDIARS/Concordia/tree/728d1bbfed7d25fddb310a39ae8e22d44bac4c41/native/src/ana/wire)) | transport の client と server。既定では動かない | client は待っていない番号のフレームで接続を切る。server は時間切れを `UNAVAILABLE` で答え、後から出た結果を捨てる。`trace` はサービスの呼び出しだけを持つ |

## 後続所有者

チェーンの操作を提供するサービスが、自分の API を [FORMAT_API.md](../FORMAT_API.md) で定義し、実装を持つ。
