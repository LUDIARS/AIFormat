---
title: シーンの体系の API
type: interface
service: example
domain: scene-structure
status: sample
---

# シーンの体系の API

[API 定義書フォーマット](../../FORMAT_API.md)の記入例である。サービス `example` と、この文書の名前と値は、
例のための仮のもので、実在の API を示さない。

## 一覧

ふだんは `spec/interface/README.md` に置く。例では一つのファイルにまとめた。

| 名前 | 口 | 答え方 | `waitMs` / `timeoutMs` | 副作用 | 使う相手 |
|---|---|---|---|---|---|
| [`scene.structure.read`](#scenestructureread) | サービス間 transport (番号は未割り当て) | チェーン | 1000 / 180000 | なし | `browser`、`editor` |
| [`scene.title.read`](#scenetitleread) | サービス間 transport (番号は未割り当て) | 単発 | 1000 / - | なし | `browser` |

## scene.structure.read

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | 編集画面が、仕様から組み立てたシーンの全体を、出来た所から表示する |
| 口 | サービス間 transport。操作の番号は未割り当て |
| 版 | 1。項目の追加は互換、`name` と `result` の意味の変更は互換でない |
| 認証と認可 | service の資格と、対象の project を読める利用者の証明 |
| 副作用 | なし |
| 使う相手 | `browser` (中継を通す)、`editor` |
| `waitMs` | 1000 |
| `timeoutMs` | 180000。体系の組み立ての上限 120 秒に、残りの単位の上限を足した |
| `retainMs` | 3600000 |
| `durable` | `false`。副作用が無いので、消えたら新しい `chain` でやり直せる |
| `cancel` | `cooperative` |
| 同時に進める数 | project ごとに 2。超えたら `CHAIN_BUSY` |

### 要求

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `project` | Id | 必須 | 登録済みの project |
| `scenes` | Id の配列 | 任意 | 1〜32 件。省くと、シーングラフにあるすべてのシーン |

### チェーンの形

```text
scene-structure
├─ spec-check                          仕様を確認
├─ fragments      after spec-check     フラグメントを返す
├─ structure      after fragments      体系を返す
└─ scene-graph    after structure      シーングラフを返す
   └─ scene-detail × シーンの数 (上限 32、並列)   シーンの詳細を返す
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 |
|---|---|---|---|---|---|---|
| `spec-check` | - | 必須 | `specs:整数, missing:Id[]` | `spec-missing` (再試行不可) | 自分 | 0.1 秒、上限 5 秒 |
| `fragments` | `spec-check` | 必須 | `fragments:Id[]` | なし | 自分 | 0.2 秒、上限 5 秒 |
| `structure` | `fragments` | 必須 | `sections:{ id:Id, title:文字列, fragments:Id[] }[]` | `llm-unavailable`、`llm-failed`、`llm-bad-output` (再試行可) | `writer` の `section.compose` (LLM) | 30 秒、上限 120 秒 |
| `scene-graph` | `structure` | 必須 | `scenes:Id[], edges:{ from:Id, to:Id }[]` | `analysis-stale` (再試行可) | 自分 | 2 秒、上限 30 秒 |
| `scene-detail`。`key` はシーンの ID | - | 任意 | `title:文字列, parts:Id[]` | `scene-not-found` (再試行不可) | 自分 | 0.3 秒、上限 15 秒 |

- 深さは 3。単位の数は最大 44 (根 1、段 4、詳細 32、`writer` が `structure` の下に足す 7)。`writer` に渡す
  `unitLimit` は、`structure` 自身を含めて 8 とする。
- 対象のシーンが 32 件を超えたら、`scene-graph` を `unit-limit` で `failed` にする。グラフの結果は返すので、呼び出し元は
  `scenes` で分けて出し直せる。
- 失敗しても、並列の `scene-detail` は止めない。
- どの単位も残る副作用は無いので、`effect` は `none` になる。
- `structure` の結果は案である。呼び出し元は表示にだけ使い、仕様として保存しない。

### 応答とエラー

| 項目 | 型 | 内容 |
|---|---|---|
| `scenes` | 整数 | 詳細を返せたシーンの数 |
| `failed` | Id の配列 | 詳細を返せなかったシーン |

`data` は `succeeded` のときだけ入れる。

| `code` | `retryable` | 条件 | 復旧 |
|---|---|---|---|
| `EXAMPLE_UNAUTHENTICATED` | 0 | 資格か証明を検証できない | 認証からやり直す |
| `EXAMPLE_FORBIDDEN` | 0 | project を読めない、または project が無い | 権限を確かめる |
| `EXAMPLE_INVALID_ARGUMENT` | 0 | 要求の表に合わない | 要求を直す |
| `CHAIN_BUSY` | 1 | 同時に進める数の上限 | 時間を置いて、同じ要求を出し直す |

根の失敗は `child-failed` とする。どの単位が失敗したかは `trace` で分かる。

### 状態と受け入れケース

固有の状態は無い。受付、読み直し、取消、期限は
[ステートフルプロセスチェーン](../../protocol/stateful-process-chain.md#状態と操作)に従う。

| 入力・状況 | 期待結果 |
|---|---|
| 体系が作成済みで、全体が 1 秒以内に終わる | `succeeded` の応答一つ。push は無い |
| 体系の組み立てに 30 秒かかる | 1 秒で `pending`。`spec-check` と `fragments` の結果が入っている。残りは push で届く |
| 5 つのシーンのうち一つが見つからない | 根は `succeeded`。`failed` に 1 件、残りの 4 件の `result` が届く |
| 体系の組み立てが 120 秒で終わらない | `structure` は `timed_out`、`scene-graph` は `skipped`、根は `failed`。`fragments` の結果は残る |
| 途中で画面を閉じる | 仕事は続く。1 時間以内に `ReadChain` で読める。`example` が再起動したら `CHAIN_NOT_FOUND` |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | `POST /api/projects/{id}/structure`。組み立てが終わるまで答えず、120 秒で 504 |
| 今の相手 | 編集画面。`editor` は使っていない |
| 変わること | 1 秒で最初の結果が見える。504 が無くなり、`structure` の `timed_out` として届く |
| 並べて動かす間 | 編集画面を新しい口に替えるまで今の口を残し、呼び出しが 14 日間無ければ消す |

## scene.title.read

| 項目 | 内容 |
|---|---|
| 目的 | 一覧の画面が、シーンの題名だけを読む |
| 口 | サービス間 transport。操作の番号は未割り当て |
| 版 | 1 |
| 認証と認可 | `scene.structure.read` と同じ |
| 副作用 | なし |
| 使う相手 | `browser` (中継を通す) |
| `waitMs` | 1000 |
| 同時に進める数 | サービス全体の上限に従う |

要求は `project:Id, scene:Id` で、どちらも必須。成功の `data` は `title:文字列`。

| `code` | `retryable` | 条件 | 復旧 |
|---|---|---|---|
| `EXAMPLE_UNAUTHENTICATED`、`EXAMPLE_FORBIDDEN`、`EXAMPLE_INVALID_ARGUMENT` | 0 | `scene.structure.read` と同じ | 同じ |
| `EXAMPLE_SCENE_NOT_FOUND` | 0 | シーンが無い | 一覧を読み直す |

読取だけで、状態は変わらない。

| 入力・状況 | 期待結果 |
|---|---|
| あるシーン | `title` を返す |
| 無いシーン | `EXAMPLE_SCENE_NOT_FOUND` |
