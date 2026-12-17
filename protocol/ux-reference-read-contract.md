---
title: UX 参照読取・版別承認契約
type: interface
service: aiformat
domain: core-domain-ux
status: planned
---

# UX 参照読取・版別承認契約

本書は Anatomia (An) と Praeforma (Pf) が UX 正本を同じ意味で読むための共通契約である。
共通書式は [FORMAT_UX.md](../FORMAT_UX.md)、consumer の責務は
[core-domain-ux-consumers.md](core-domain-ux-consumers.md)、サービス間で運ぶ土台は
[service-transport.md](service-transport.md)を参照する。本書は提案仕様であり、
An / Pf に API や検査が実装済みであることを示さない。

## 識別と resolver

`documentId` は UX 文書 frontmatter の `id` であり、ファイル名から生成しない。
参照の完全な識別子は次の組である。

| field | 契約 |
|---|---|
| `repositoryId` | An に登録された正規 repository の stable ID |
| `path` | repository root 基準、`/` 区切り、`..` と root 外 symlink を許さない相対パス |
| `documentId` | frontmatter `id`。repository 内で一意 |
| `contentHash` | BOM を含む正本の生 UTF-8 bytes の SHA-256、小文字 hex |
| `branch` | 読取対象 branch。省略時の既定 branch も応答に明示 |
| `revision` | branch 上で実際に読んだ commit ID |

hash 前に改行、BOM、Unicode、末尾空白、frontmatter を正規化しない。文字列へ decode できない
UTF-8 は `invalid` であり、置換文字を入れた派生文字列の hash を正本 hash としない。

正本の bytes は、対象 `revision` の commit の tree に記録された blob の内容である。working tree の
file や、checkout のときの改行変換 (`core.autocrlf`、`.gitattributes` の `text` / `eol`) と filter を
通した bytes を読まない。同じ commit を読めば、読み手の OS や Git の設定によらず同じ `contentHash` に
なる。Git の blob ID を `contentHash` の代わりにしない。

`documentId` は frontmatter `id` の文字列をそのまま使い、大文字と小文字を区別して完全一致で照合する。

`path` も正規化せず、repository の tree に記録された UTF-8 bytes の完全一致で照合する。大文字と
小文字を区別し、Unicode の NFC / NFD を畳まない。したがって大文字小文字や正規化形だけが異なる
二つの path は別の文書であり、要求 path が完全一致しなければ `missing` とする。先頭の `/`、空の
segment、`.` / `..` の segment、`\` を含む要求 path は `UX_REQUEST_INVALID` で拒否する。

本契約が document として返す対象は repository の `spec/ux/` 配下だけである。一覧は `spec/ux/` の外の
file を含めず、`spec/ux/` で始まらない要求 path は `UX_REQUEST_INVALID` で拒否する。この判定は bytes を
読む前に行い、対象外の file の存在、hash、本文を `missing` や `invalid` の document として返さない。
参照整合の検査のために `spec/domains/` のドメイン定義も読むが、その内容は document として返さない。

一覧に入るのは、`spec/ux/` 配下 (下位の directory を含む) の tree entry のうち、名前が `.md` で終わる
ものである。regular file でない entry (symlink、submodule) は辿らず、内容も読まない。名前が `.md` で
終わる symlink は `invalid` の document と `not_regular_file` 診断で返し、`contentHash` を null とする。
要求 path の途中の segment が symlink である場合、tree にその path は無いので `missing` である。

`branch` と `revision` は次のように解決する。応答の `revision` は常に完全な commit ID であり、
要求の短縮 ID は受理しない。

| 要求 | 解決 |
|---|---|
| どちらも省略 | 既定 branch の先頭 commit |
| `branch` だけ | その branch の先頭 commit |
| `revision` だけ | `UX_REQUEST_INVALID`。`revision` は `branch` と組で指定する |
| 両方 | `branch` から到達できる commit として読む |
| 存在しない `branch`、または指定 branch から到達できない `revision` | `UX_REVISION_NOT_FOUND`。別の branch を探して読まない |
| 短縮 ID など commit ID の形式でない `revision` | `UX_REQUEST_INVALID` |

`branch` は branch 名 (`main`、`feature/x`) で指定し、受け手は `refs/heads/` の下の ref として解決する。
tag、remote-tracking ref、`HEAD` を branch として解決しない。`refs/heads/main` のような完全な ref 名も
branch 名として読むので、その名前の branch が無ければ `UX_REVISION_NOT_FOUND` になる。

An の project registry の ID は、登録時に指定した `id` か `name` の slug であり、同じ ID で root が
異なる登録には root path の hash が suffix として付く。`id` と `rootPath` は登録後の identity である。
したがって An API の任意の `projectId` を検証なしに `repositoryId` と見なしてはならない。

照合は An の中で行う。Pf の `anatomiaRepo` は An の登録 ID を表す文字列であり、Pf はそれを An へ渡す。
An は正規登録の ID、canonical remote、root を照合して一つに決め、Pf へは `repositoryId` と分類だけを
返す。root の path と remote の URL は An の外へ出さないので、Pf は root を受け取らず、照合もしない。
本契約の読取で、Pf が手元の同名の directory を探して repository を対応付けることもしない。
alias / linked worktree は同じ正規 repository へ畳める場合だけ許可し、複数登録、異なる remote の同名
repository、登録 root の食い違いを診断して判定不能にする。private repository の local path や
credential を consumer payload や診断へ露出しない。

canonical remote は、同じ repository を指す表記の違いを同一と判定できる形にする。scheme (`https`、
`ssh`、scp 形式) の違い、host の大文字と小文字、末尾の `.git` と `/` を畳む。userinfo と credential は
比較の前に落とし、保存しない。path の大文字と小文字は畳まない。

既定 branch は登録が持つ値であり、An の手元の checkout の状態 (detached HEAD を含む) から決めない。

## 価値 ID の抽出と参照

価値節は `どの価値を実現するか` と旧見出し `何を勝ちとするか` のどちらも受理する。抽出は次の規則で行う。

1. 見出しは ATX 形式 (`#` から `######`) の行とし、レベルを問わない。`#` と前後の空白を除いた文字列が
   上の二つの見出しのどちらかと完全一致する行を、価値節の見出しとする。
2. 価値節は、その見出しの次の行から、同じレベル以上の次の見出しの手前までである。
3. fenced code block (`` ``` `` または `~~~`) の中の行は、見出しとしても table としても読まない。
4. 価値節の中で最初に現れる Markdown table だけを読む。header 行と separator 行を除いた各行が
   一つの価値である。
5. 列は位置で読み、header の文言を問わない (サンプルの先頭列の header は `ID` である)。先頭から順に
   `valueId / statement / criteria / evidence / status` とする。5 列に満たない行の欠けた列は null とし、
   6 列目以降は読まない。cell の中の `\|` は列の区切りとして読まない。
6. cell の値は前後の空白だけを除く。強調 (`**UX-W1**`) や code span などの記法を剥がさない。

先頭列の値が `^[A-Z][A-Z0-9]*(?:-[A-Z0-9]+)+$` に一致しなければ `invalid_value_id` とする。記法の付いた
値もこの規則で `invalid_value_id` になる。一文書内の重複は `duplicate_value_id` である。価値節の見出しが
無い、二つ以上ある、または節に table が無い文書は `invalid_value_section` とする。

同じ ID は別文書に存在できるため、同一 repository 内の参照は `{ documentId, valueId }`、
cross-repository 参照は `{ repositoryId, documentId, valueId }` を用いる。参照先に無い ID は
`broken_value_reference` である。ただし、文書の本文から他の文書の価値を指す記法は
[FORMAT_UX.md](../FORMAT_UX.md) に定めが無い (サンプルは散文で `UX-W1 / UX-W2` と書いている)。記法が
定まるまで、reader は本文から価値への参照を抽出せず、`broken_value_reference` は「価値 ID を運ぶ要求」の
UX 参照に対してだけ判定する。

既存の `UX-W1`、`UX-C1` 等は利用者への価値を指す安定 ID であり、表示呼称や見出しの変更で
改名しない。新規 wire field は `valueIds` とする。移行 adapter は旧 `winIds` を受け取って
同じ意味へ正規化してよい。両 field があり内容が異なる場合は黙って一方を採らず
`conflicting_value_id_fields` とする。これは要求 payload の不整合であり、文書内容の
`readState: invalid` ではない。要求として拒否する (`UX_REQUEST_INVALID`)。

## 独立した三つの状態軸

### 読取状態 `readState`

| 値 | 意味 | 本文閲覧 |
|---|---|---|
| `missing` | 対象 path または文書が存在しない | 不可 |
| `invalid` | UTF-8、frontmatter、ID、参照整合等が不正 | 診断用 raw 表示だけ可 |
| `stale` | cache は読めるが要求 branch / revision の取得結果ではない | stale 明示で可 |
| `unavailable` | An の server credential の権限不足、通信、provider 障害等で現行版を取得できず、有効な cache も無い | 不可 |
| `ready` | 対象 branch / revision の bytes を読み、参照整合検査が正常終了 | 可 |

`ready` は読取・参照整合が正常という意味だけで、人間承認を含まない。旧 combined enum
`missing / invalid / draft / stale / unavailable / ready` を受け取る adapter は、`draft` を
`authoredLifecycle: draft` に分ける。原文 bytes と参照先 snapshot を再検証できた場合だけ
`readState: ready` とし、再検証不能なら cache の有無に応じ `stale` または `unavailable` と
`legacy_draft_unverified` 診断を返す。新規 API は `draft` を read state として返さない。

一つの document に複数の条件が当たるときは、本文の閲覧をより強く制限する値を採り、残りの条件は
`diagnostics[]` と `cache` で示す。順は次のとおり。

1. 返せる bytes が無い。provider が不在を確認できたなら `missing`、確認できないなら `unavailable`。
2. 返す bytes が不正である。現行取得でも cache でも `invalid`。cache 由来であることは `cache` の
   `source*` と `requested*` の違いで分かる。
3. 返す bytes は正常だが、要求 snapshot の取得結果と確認できない。`stale`。
4. どれにも当たらない。`ready`。

### 本文 lifecycle `authoredLifecycle`

本文 frontmatter が表す作成段階を `draft / review / published / retired` として扱う。
これは作者側の lifecycle であり、人間承認の証跡ではない。旧 `status: approved` は互換 reader が
`published` に写像し `legacy_authored_status` を出してよいが、それだけで approval を作らない。

frontmatter は、file の先頭の `---` の行から次の `---` の行までの YAML である。先頭の BOM は解釈の前に
読み飛ばす (hash には含める)。[FORMAT_UX.md](../FORMAT_UX.md) §2 の field を次のとおり検証し、
違反は `invalid_frontmatter` とする。

| field | 条件 |
|---|---|
| `title`、`id`、`service`、`owner` | 空でない文字列 |
| `type` | `feature` |
| `ux_definition` | 整数 |
| `ux_scope` | `product / core-domain` |
| `status` | `draft / review / published / retired`、または互換入力の `approved` |
| `domain`、`product_ux` | `ux_scope: core-domain` では空でない文字列 |

`status` が無い、または上の値でない文書は `invalid_frontmatter` であり、`authoredLifecycle` を null と
する。別の値へ読み替えない。`ux_definition` が無い file も、`spec/ux/` に置かれている以上、一覧から
黙って外さず `invalid_frontmatter` で返す。`ux_definition` が 1 以外の整数であれば、reader が対応して
いない版として `unsupported_ux_definition` とし、本文を v1 の規則で解釈しない (`ux: null`)。
`product_ux` は repository root 基準の path として「識別と resolver」の path の規則で検証し、同じ
revision の `ux_scope: product` の文書を指さなければ `broken_product_ux_reference` とする。

### 版別承認 `approvalState`

`unknown / unavailable / unreviewed / approved / changes_requested / revoked / stale` を別保存する。
`unreviewed` は権限ある承認 provider への照会が成功し、対象版の承認 record が無い状態である。
provider が未対応または authoritative store を特定できない場合は `unknown`、provider への照会が
失敗した場合は `unavailable` とし、どちらも「未承認と確認済み」にしない。承認の identity は
`repositoryId / documentId / contentHash / approvalScope` に結び付け、`branch / revision` は承認時の
来歴と、承認 scope が明示的に branch / revision を制約する場合の照合値として記録する。
無関係な commit や merge だけで同じ本文の承認を失効させない。一方、対象本文、参照する価値・制約・
依存文書の fingerprint、承認 scope、承認権限が変わった場合は再評価する。再評価の対象となった
承認、すなわち承認時の `contentHash` または依存 fingerprint が現在版と一致しない承認は
`stale` とし、`approved` として扱わない。record はさらに
`approverRole / approvedAt / recordId` を持つ。

`approvalState` と `approvalScope` は軸と概念の名前であり、wire では一つの `approval` object に
まとめて運ぶ。同じ値を top-level の `approvalState` 等へ重複して置かない。

| wire field | 内容 |
|---|---|
| `approval.state` | 上記 `approvalState` の値 |
| `approval.scope` | 上記 `approvalScope` |
| `approval.recordId` | 承認 record の ID |
| `approval.approverRole` | record を作った者の role |
| `approval.approvedAt` | record の作成時刻。UTC の ISO 8601 |

record が存在しない `unknown / unavailable / unreviewed` では `recordId / approverRole / approvedAt` を
null とする。record に基づく `approved / changes_requested / revoked / stale` では三つとも non-null とする。
`ready + unreviewed` は閲覧・対話・変更提案に使えるが、承認済み UX を要求する委託や受け入れは拒否する。
`ready + unknown` と `ready + unavailable` も本文閲覧はできるが、承認必須の行為は拒否し、確認不能の
理由を表示する。
`readState: stale` の版を新たに承認しない。

`approval` は `readState` が `ready` または `stale` の document にだけ付け、それ以外では null とする。
`stale` の document の `approval` は、返した cache の版 (`cache.sourceContentHash`) に対する状態であり、
consumer はそれを要求した版の承認として使わない。承認必須の行為に使えるのは `readState: ready` かつ
`approval.state: approved` の document だけである。同じ identity に複数の record があるときは、
作成が最も新しい record の状態を返す。

承認 provider の契約はまだ無い。`approval.scope` の値域、異なる scope の record が複数あるときに
どれを返すか、scope が branch / revision を制約する場合の表現は「未確定」に挙げる (例の `document` は
仮の値である)。consumer は、自分が解釈できない `approval.scope` の承認を `approved` として扱わない。
provider への照会が失敗したときは `approval.state: unavailable` と `approval_provider_unavailable` 診断を
返す。

## 診断と cache freshness

診断は一件に短絡せず、独立に確認できた異常を `diagnostics[]` で同時に返す。例えば
重複文書 ID、重複価値 ID、`product_ux` 参照切れ、domain `specRefs` の片方向、repository 解決競合を
一応答で提示する。各診断は `code / severity / documentId? / path? / valueId? / relatedPath?` を持つ。
機密の repository path、remote credential、本文断片は既定で含めない。

`severity` は `error / warning` の二値とする。`error` はその document または要求を現行の正常な入力として
使えないことを示し、`warning` は使えるが互換処理等が働いたことを示す。v1 の診断 code は次のとおり。

| code | severity | 意味 | 置き場所と影響 |
|---|---|---|---|
| `invalid_utf8` | error | bytes を UTF-8 として decode できない | document。`invalid` |
| `invalid_frontmatter` | error | frontmatter を解釈できない、または必須 field が不正 | document。`invalid` |
| `duplicate_document_id` | error | 同じ `documentId` が repository 内の複数文書にある | 該当する各 document。`invalid`。相手を `relatedPath` に示す |
| `unsupported_ux_definition` | error | `ux_definition` が reader の対応していない版 | document。`invalid` |
| `not_regular_file` | error | tree entry が regular file でない (symlink など) | document。`invalid` |
| `invalid_value_section` | error | 価値節の見出しが無い、二つ以上ある、または節に table が無い | document。`invalid` |
| `invalid_value_id` | error | 価値 ID が形式に一致しない | document。`invalid` |
| `duplicate_value_id` | error | 一文書内で価値 ID が重複 | document。`invalid` |
| `broken_value_reference` | error | 参照先の文書に無い価値 ID を参照 | 要求の UX 参照で判定し、`UX_REQUEST_INVALID` の `error.diagnostics[]`。文書の本文からの参照は記法が未確定のため v1 では判定しない |
| `broken_product_ux_reference` | error | `product_ux` の参照先を解決できない | document。`invalid` |
| `one_way_spec_ref` | error | `domain` とドメイン定義の `specRefs` が片方向 | document。`invalid` |
| `legacy_draft_unverified` | error | 旧 `draft` state を再検証できない | document。`stale` または `unavailable` |
| `provider_unavailable` | error | provider 障害で現行版を確認できない | document。`stale` または `unavailable` |
| `legacy_authored_status` | warning | 旧 `status: approved` を `published` へ写像した | document。`readState` を変えない |
| `approval_provider_unavailable` | warning | 承認 provider への照会が失敗した | document。`readState` を変えず、`approval.state` を `unavailable` にする |
| `repository_resolution_conflict` | error | repository の登録が競合している | 応答 top-level の `diagnostics[]`、または `UX_REPOSITORY_AMBIGUOUS` の `error.diagnostics[]` |
| `conflicting_value_id_fields` | error | 要求の `valueIds` と `winIds` が不一致 | `UX_REQUEST_INVALID` の `error.diagnostics[]` |

特定の document に属さない診断は応答 top-level の `diagnostics[]` に置き、document の診断と同じ応答で
返す。`repository_resolution_conflict` は、要求の `projectId` が一つの正規登録に一致して文書を読めるが、
registry に同じ repository の別の登録や衝突する alias が残っている場合に top-level へ置く。要求の
`projectId` が複数の登録に当たり一つに決められない場合は、`UX_REPOSITORY_AMBIGUOUS` の
`error.diagnostics[]` に置く。どちらの場合も、subject が閲覧できない登録を診断に出さない。
code の追加は互換な変更である。consumer は未知の code を捨てず、`severity` に従って扱う。

cache は document ごとに `fetchedAt / sourceBranch / sourceRevision / sourceContentHash /
requestedBranch / requestedRevision / dependencyFingerprints[]` を保持する。一つの応答に現行取得の
document と cache から返した document が混在し得るため、collection 全体で一つの cache 情報に
まとめない。dependency fingerprint は参照先 UX 文書、
product UX、domain 定義とその `specRefs` 等の `{ repositoryId, path, documentId?, contentHash }` を含む。
freshness は時刻や元文書 hash だけでなく、要求した branch revision の参照 snapshot 全体が同じかで
判定する。元文書 hash が同じでも参照先 UX / domain spec が変わった古い snapshot は `stale` とする。
provider が現行 revision と依存 fingerprint を確認できないとき、cache を `ready` に昇格させない。
`revision` を省いた要求では、要求のたびに provider で branch の先頭 commit を解決し、cache の
`sourceRevision` と比べる。前回の取得からの経過時間だけを根拠に、cache を現行版として返さない。

v1 の依存は同じ repository の中に限る (`product_ux` とドメイン定義は repository 内の相対 path である)。
cross-repository の依存を扱う版では、subject が閲覧できない repository への参照を、未登録の repository への
参照と同じに扱う。その repository の `path / documentId / contentHash` を `dependencyFingerprints[]`、
`relatedPath`、診断のどれにも出さず、参照先の存在や価値 ID の有無が分かる違いを応答に作らない。
stale cache と provider 障害が同時なら `readState: stale` と `provider_unavailable` 診断を返す。

## v1 API payload 案（未実装）

An への要求と応答は [サービス間 transport](service-transport.md) のフレームで運び、HTTP の method、path、
status、header を使わない。operation は `ux.documents.read` (番号 `0x0101`) とする。An は次の要求を受け、
登録済み repository を解決した後に、その下の応答を返す。`params.projectId` には呼び出し元が持つ An の
登録 ID (Pf では `anatomiaRepo`) を入れる。An は「識別と resolver」のとおり正規 repository へ解決し、
結果を応答の `repository.repositoryId` で返す。

| フレームの field | 値 |
|---|---|
| `operation` | `0x0101` |
| `contractVersion` | 1 |
| `serviceAuth` | 呼び出し元 service の資格情報 |
| `subjectAuth` | 利用者 subject の証明。利用者のいない要求では長さ 0 |
| `params` | 次の map |

`params` と応答は CBOR で運ぶ。本書は、その中身を JSON の表記で示す。

```json
{
  "projectId": "an-project-id",
  "branch": "main",
  "revision": "4f2a9c1e8b7d6a5f4e3d2c1b0a9f8e7d6c5b4a39"
}
```

`branch` と `revision` は「識別と resolver」の表のとおり省略できる。応答は次の形とする。

```json
{
  "contractVersion": 1,
  "repository": { "repositoryId": "an-stable-id", "branch": "main", "revision": "4f2a9c1e8b7d6a5f4e3d2c1b0a9f8e7d6c5b4a39", "listing": "provider" },
  "documents": [{
    "path": "spec/ux/product.md",
    "documentId": "UX-PRODUCT",
    "contentHash": "<sha256>",
    "readState": "ready",
    "authoredLifecycle": "draft",
    "approval": { "state": "unreviewed", "scope": "document", "recordId": null, "approverRole": null, "approvedAt": null },
    "valueIds": ["UX-W1"],
    "sourceText": "---\n...\n---\n# Product UX\n...",
    "ux": {
      "title": "Product UX",
      "uxScope": "product",
      "domain": null,
      "productUx": null,
      "values": [{
        "valueId": "UX-W1",
        "statement": "利用者に起きる望ましい変化",
        "criteria": "判断方法・条件",
        "evidence": "証拠",
        "status": "未測定"
      }],
      "bodyMarkdown": "# Product UX\n..."
    },
    "cache": {
      "fetchedAt": "2026-09-07T00:00:00Z",
      "sourceBranch": "main",
      "sourceRevision": "4f2a9c1e8b7d6a5f4e3d2c1b0a9f8e7d6c5b4a39",
      "sourceContentHash": "<sha256>",
      "requestedBranch": "main",
      "requestedRevision": "4f2a9c1e8b7d6a5f4e3d2c1b0a9f8e7d6c5b4a39",
      "dependencyFingerprints": []
    },
    "diagnostics": []
  }],
  "diagnostics": [],
  "body": "full"
}
```

`cache` は document 単位の field である。現行取得の document は `sourceBranch / sourceRevision` が
`requestedBranch / requestedRevision` と一致し、`sourceContentHash` が `contentHash` と一致する。
cache から返した `stale` document は実際に読んだ取得元を `source*` に、要求を `requested*` に持つ。
`requestedRevision` は要求が解決された commit ID であり、要求が revision を省略し provider が branch を
解決できなかった場合は null とする。返す bytes が無い `missing` / `unavailable` document は
`cache: null` とする。

`ux` は `sourceText` からの抽出であり、次の field だけを持つ。

| field | 由来 |
|---|---|
| `title` | frontmatter `title` |
| `uxScope` | frontmatter `ux_scope` |
| `domain` | frontmatter `domain`。`ux_scope: product` では null |
| `productUx` | frontmatter `product_ux`。`ux_scope: product` では null |
| `values[]` | 価値節の table。列の対応は「価値 ID の抽出と参照」のとおり |
| `bodyMarkdown` | `sourceText` から frontmatter を除いた本文 |

frontmatter の `id` は `documentId`、`status` は `authoredLifecycle` として document に置き、`ux` に
重ねて置かない。document の `valueIds` は `ux.values[].valueId` を table の順に並べたものである。
`service` と `owner` は v1 の `ux` に写さない。問題、シナリオ、制約、対応関係の節は v1 では構造化せず、
`bodyMarkdown` で返す。構造化した field が必要になったら、互換な任意 field として追加する。

collection は取得できた snapshot について成功応答を返し、文書単位の異常を失わず並べる。
`ready` document は上例の non-null `documentId / contentHash / sourceText / ux` を持つ
(`body: none` で省いた本文を除く)。
`ready` 以外の document も `path / readState / diagnostics` を必須とする。`missing` は
`documentId` が null になるため、`path` が唯一の識別子である。
`invalid` document は取得できた bytes の hash は保持するが、
UTF-8 decode 不能なら `sourceText: null`、構文抽出不能なら `ux: null` とする。要求 path が無い
`missing` document は `documentId / contentHash / sourceText / ux: null` とする。An の server credential の
権限不足や provider 障害で bytes を取得できない `unavailable` も同じ nullable field と原因診断を持つ。
利用者 subject の閲覧権限の不足は `unavailable` にせず、「存在の非開示」に従う。これにより invalid / missing を
空配列と区別し、他文書の同時診断も返せる。`UX_REQUEST_INVALID` は要求自体が不正な場合に限り、
文書内容の `invalid` は collection 全体を error にしない。

document の field は `readState` ごとに次のとおりとする。

| `readState` | `documentId` / `contentHash` | `authoredLifecycle` / `valueIds` / `sourceText` / `ux` | `approval` | `cache` |
|---|---|---|---|---|
| `ready` | non-null | non-null (`body: none` で省いた本文を除く) | object | object |
| `stale` | 返した cache の版の値 | 返した cache の版の値 | object | object |
| `invalid` | bytes を読めたら `contentHash`、frontmatter の `id` を読めたら `documentId`。読めなければ null | 取り出せたものだけ。取り出せなければ null | null | 返した bytes があれば object |
| `missing` / `unavailable` | null | null | null | null |

`valueIds` の null は価値を抽出できなかったことを表し、価値が無いことを表す空の配列と区別する。

成功応答と `UX_SOURCE_UNAVAILABLE` は、要求 snapshot の文書一覧を確定できるかで分ける。

| 状況 | 応答 |
|---|---|
| provider から要求 revision の文書一覧を取得できた | 成功応答、`listing: provider`。bytes を取得できない文書は、cache があれば `stale`、無ければ `unavailable` |
| provider は停止しているが、要求 repository の cache に文書が一件以上ある | 成功応答、`listing: cache`。cache の文書を `stale` と `provider_unavailable` 診断で返す |
| provider から文書一覧を取得できず、返せる cache も一件も無い | `UX_SOURCE_UNAVAILABLE`。`documents: []` の成功応答にしない |

`UX_SOURCE_UNAVAILABLE` は「列挙できる文書が無い」場合だけに使い、一部の文書が読めないことを理由に
collection 全体を error にしない。逆に、文書が存在しないことを確認できていない状態を空の成功応答で返さない。

`repository.listing` は文書一覧の由来を `provider / cache` で示す。`provider` のときだけ
`documents[]` は要求 revision の完全な一覧であり、一覧に無い文書は存在しないと扱える。`cache` の
ときは cache にある文書だけが並ぶため、consumer は一覧に無いことを `missing` と解釈しない。
このとき provider が要求 branch を解決できていなければ `repository.revision` は null とする。
`missing` は、provider が要求 revision にその path が無いことを確認できた場合だけ返す。`listing: cache`
で cache に無い path を要求された場合は、存在を確認できていないので `unavailable` と
`provider_unavailable` 診断を返す。

### 応答の絞り込み

collection は既定で `spec/ux/` 配下の全文書の本文を返す。要求の `params` の次の任意 field で応答を絞れる。

| field | 動作 |
|---|---|
| `path` (文字列の配列) | 指定した path の文書だけを返す。provider が存在しないと確認した path は `missing` の document として返す |
| `body: "none"` | `sourceText` と `ux.bodyMarkdown` を null にして返す。識別子、状態、`ux.values`、診断は省略しない |

UX 文書は product と core domain ごとの数件を想定するため、v1 は分割取得 (pagination) を定めない。
必要になった時点で互換な任意 field として追加する。

応答は適用した本文方針を top-level の `body` (`full / none`) で必ず示す。consumer は `body: none` の
null を、decode 不能による `sourceText: null` と混同しない。`body: none` の応答の `contentHash` は
本文を取得していなくても正本 bytes の hash であり、hash の照合と承認状態の確認に使える。
`ux.bodyMarkdown` は `sourceText` から frontmatter を除いた派生であり、hash の対象にしない。

`path` を指定した応答の `documents[]` は要求した path の結果であり、repository の一覧ではない。
`path` を指定した要求で provider が停止している場合、要求した path のうち cache にあるものが一件も
無ければ `UX_SOURCE_UNAVAILABLE` とし、一件でもあれば成功応答で残りを `unavailable` として返す。

### 版と互換性

`contractVersion` は整数とし、要求と応答の両方に入れる。要求ではフレームの `contractVersion`、応答では
map の `contractVersion` である。互換な変更では上げず、非互換な変更でだけ上げる。受け手は対応している
版の要求だけを受理する。

| 変更 | 扱い |
|---|---|
| 応答への任意 field の追加、診断 code と error code の追加 | 互換。版を上げない |
| field の削除・改名・型や意味の変更、必須 field の null 化 | 非互換。版を上げる |
| `readState / authoredLifecycle / approval.state / severity` への値の追加 | 非互換。版を上げる |
| `listing / body` への値の追加 | 互換。版を上げない |

consumer は応答の未知の field を無視してよいが、射影や cache へ写すときに既知の識別子、状態、診断を
落とさない。未対応の `contractVersion` の payload は部分的に解釈せず、全体を拒否する。
`readState / approval.state` 等に未知の値があれば、`ready` や `approved` へ読み替えず、その document を
承認必須の行為に使わない。未知の `listing` は `cache` と同じく不完全な一覧として扱い、未知の `body` は
本文が省かれ得るものとして扱う。

要求の未知の入力は、種類で扱いを分ける。読取の要求 (`ux.documents.read` と Pf の射影の読取) の `params` の
未知の field は、綴りの誤りを黙って無視しないよう `UX_REQUEST_INVALID` で拒否する。「価値 ID を運ぶ要求」の
未知の field は、送り手と受け手を段階的に更新できるよう受け手が無視してよい。未対応の `contractVersion` の
要求は、どちらの場合も `UX_REQUEST_INVALID` で拒否する。

Pf は `anatomiaRepo` を An に解決させ、上記識別子と状態を失わない射影を返す。射影の payload は An の
成功応答と同じ形とし、識別子、状態、診断の field 名と値を変えない。Pf が加える情報は、互換な任意
field として加える。射影を他の service へ返す場合は、An と同じく
[サービス間 transport](service-transport.md) で運ぶ。Pf 自身の frontend へ返す場合は Pf の frontend
向けの経路 (例えば `GET /api/projects/{pid}/anatomia/ux-context?branch=<branch>&revision=<revision>`。
Pf の現行の An 関連の route は `/api/projects/{pid}/anatomia/` の下にある) で運び、
「HTTP で運ぶ場合」に従う。Pf は resolver の検証結果 `repositoryResolution` を
`resolved / ambiguous / unregistered` のいずれかに分類し、応答へ一対一で対応させる。
同じ結果を成功応答の payload と error の両方で表さない。

| `repositoryResolution` | 応答 |
|---|---|
| `resolved` | 成功応答。射影を返す |
| `ambiguous` | `UX_REPOSITORY_AMBIGUOUS` |
| `unregistered` | `UX_REPOSITORY_UNREGISTERED` |

閲覧権限の無い subject は「存在の非開示」に従い `unregistered` に分類するため、権限不足を表す独立した
値を持たない。frontend 向けの route は後続 Pf task で現行 route / schema と照合する。

### 価値 ID を運ぶ要求（未実装）

上記二つの読取は価値 ID を入力に取らない。v1 で `valueIds` (互換入力 `winIds`) を受け取る要求は
次の二つであり、`conflicting_value_id_fields` はこの二つに対して判定する。

1. [UX 価値対話契約](ux-value-dialogue.md)の対話 session 作成要求。
2. Pf が Cc へ委託する payload の UX 参照。

どちらも、版を固定した文書と価値 ID の組を次の「UX 参照」の形で運ぶ。本契約が定めるのはこの一件の
参照の形と検証規則だけであり、参照を収める payload の構造や key 名は受け手の契約が定める。

```json
{
  "document": {
    "repositoryId": "an-stable-id",
    "path": "spec/ux/product.md",
    "documentId": "UX-PRODUCT",
    "contentHash": "<sha256>",
    "branch": "main",
    "revision": "4f2a9c1e8b7d6a5f4e3d2c1b0a9f8e7d6c5b4a39"
  },
  "valueIds": ["UX-W1"]
}
```

受け手は、UX 参照の `document.repositoryId` について subject の閲覧権限を先に確かめる。権限が無ければ
「存在の非開示」に従い、未登録の repository を指した場合と同じ応答を返す。価値 ID の有無は、その後に
検証する。

受け手は UX 参照を次の規則で検証する。どちらの不正も `UX_REQUEST_INVALID` で要求を拒否し、
原因を `error.diagnostics[]` に入れる。参照を黙って落として処理を続けない。

| 不正 | 診断 |
|---|---|
| `valueIds` と `winIds` の両方があり、順序を無視した集合として一致しない | `conflicting_value_id_fields` |
| `document` が `contentHash` で固定した版に、指定した価値 ID が無い | `broken_value_reference` |

### error

error は [サービス間 transport](service-transport.md) の `error` フレームで返す。本契約の code と番号は
次のとおり。番号の正本は [README.md](README.md) の「番号の割り当て」である。

| 番号 | code | `retryable` |
|---|---|---|
| `0x0101` | `UX_UNAUTHENTICATED` | 0 |
| `0x0102` | `UX_ACCESS_FORBIDDEN` | 0 |
| `0x0103` | `UX_REPOSITORY_UNREGISTERED` | 0 |
| `0x0104` | `UX_REVISION_NOT_FOUND` | 0 |
| `0x0105` | `UX_REPOSITORY_AMBIGUOUS` | 0 |
| `0x0106` | `UX_REQUEST_INVALID` | 0 |
| `0x0107` | `UX_SOURCE_UNAVAILABLE` | 1 |

`retryable` は、要求を変えずに時間を置いて送り直せば成功し得る場合だけ 1 とする。
`UX_UNAUTHENTICATED` は資格情報を取り直す必要があるので 0 とする。フレームの `diagnostics` には、
「診断と cache freshness」の診断の配列を入れる。本書が `error.diagnostics[]` と書くのはこの配列である。
文書内容の不正は error にせず、成功応答内の `readState: invalid` と document 診断で返す。

受け手は要求を次の順に判定し、先に当たった error を返す。repository を見ないと分からない error を、
閲覧権限を確かめる前に返さない。

| 順 | 判定 | error |
|---|---|---|
| 1 | フレームの固定長の部分と `operation` ([サービス間 transport](service-transport.md)) | `TRANSPORT_*` |
| 2 | `serviceAuth` と `subjectAuth` の検証 | `UX_UNAUTHENTICATED` |
| 3 | Tool JWT の scope | `UX_ACCESS_FORBIDDEN` |
| 4 | フレームの `contractVersion`。未対応の版では `params` を解釈しない | `UX_REQUEST_INVALID` |
| 5 | `params` の CBOR としての解釈 | `TRANSPORT_MALFORMED` |
| 6 | repository を見ずに判定できる要求の形 (未知の field、path、`revision` の形式) | `UX_REQUEST_INVALID` |
| 7 | repository の解決と subject の閲覧権限 | `UX_REPOSITORY_UNREGISTERED`、`UX_REPOSITORY_AMBIGUOUS` |
| 8 | `branch` と `revision` の解決 | `UX_REVISION_NOT_FOUND` |
| 9 | 文書一覧と bytes の取得、UX 参照の価値 ID の検証 | `UX_SOURCE_UNAVAILABLE`、`UX_REQUEST_INVALID` |

### HTTP で運ぶ場合

Pf が自身の frontend へ射影を返す経路など、[サービス間 transport](service-transport.md) の対象外の経路で
本契約の応答を HTTP で返す場合は、body を JSON にする。成功応答は同じ field の JSON、error は次の
envelope とし、`code` には名前を入れる。

```json
{ "error": { "code": "UX_REPOSITORY_AMBIGUOUS", "message": "Repository registration is ambiguous", "retryable": false, "diagnostics": [] } }
```

この場合も `code` を正本とする。status は次のとおり対応させ、status だけから意味を決めない。

| 応答 | status |
|---|---|
| 成功応答 | 200 |
| `UX_UNAUTHENTICATED` | 401 |
| `UX_ACCESS_FORBIDDEN` | 403 |
| `UX_REPOSITORY_UNREGISTERED`、`UX_REVISION_NOT_FOUND` | 404 |
| `UX_REPOSITORY_AMBIGUOUS` | 409 |
| `UX_REQUEST_INVALID` | 422 |
| `UX_SOURCE_UNAVAILABLE` | 503 |

error の body は上の envelope であり、`error` は object である。Cernere の REST と An / Pf の現行の
API は `error` が文字列の形 (`{ "error": "<文字列>" }`) なので、`body.error` を文字列として扱う client を
本契約の応答にそのまま使わない ([FORMAT_AUTH.md](../FORMAT_AUTH.md) §2.4)。

### 存在の非開示

対象 repository の閲覧権限が無い subject には、repository が登録済みでも未登録と同じ
`UX_REPOSITORY_UNREGISTERED` を返す。`code`、`message`、`diagnostics` のどれでも
未登録の場合と区別できないようにする。したがって `UX_REVISION_NOT_FOUND` と
`UX_SOURCE_UNAVAILABLE` は閲覧権限のある subject にだけ返す。

resolver の競合は、候補を一つに推測して解決しない。競合する候補のすべてを subject が閲覧できる
場合だけ `UX_REPOSITORY_AMBIGUOUS` を返し、診断に候補を示す。閲覧できない候補が一つでも
含まれる場合は、閲覧できる候補へ解決せず、未登録と同じ `UX_REPOSITORY_UNREGISTERED` を返す。閲覧できない候補の存在、件数、
名前を `code` や診断で示さない。競合そのものは An の運用者向けの記録に残し、登録の修正で解消する。

`UX_ACCESS_FORBIDDEN` は Tool JWT の scope 不足に限り、repository の解決より前に判定する。
したがって `UX_ACCESS_FORBIDDEN` から repository の存在は分からない。本契約の operation は読取専用であり、変更提案や
承認の権限不足は、それらを受け付ける契約が自身の error で返す。

### サービス間の認証と認可

private repository の取得権限は An の server-side credential 境界に置き、Pf / browser / LLM へ
token、credential 付き remote、local root を渡さない。ただし server credential が読めるという
理由だけで任意の利用者へ開示しない。接続の相手は [サービス間 transport](service-transport.md) の TLS の
相互認証で確かめる。その上で、Pf から An への要求は次の二つを要求ごとに分けて運ぶ。

| 運ぶもの | 方式 |
|---|---|
| 呼び出し元 service | [FORMAT_AUTH.md](../FORMAT_AUTH.md) §1.2 の Tool JWT を要求の `serviceAuth` に入れる。An は署名、期限、`scopes` を検証する |
| 利用者 subject | Cernere が発行・署名した証明を要求の `subjectAuth` に入れ、An が検証して subject を得る |

利用者 subject の証明は次の要件を満たす。Pf が利用者について持つ token
([FORMAT_AUTH.md](../FORMAT_AUTH.md) §2.2 の `projectToken`) は `aud` が Pf 自身なので、An へ転送しても
An 宛てにならず、この要件を満たさない。Cernere 自身の利用者 access token は宛先を限定する claim を
持たず、受け取った service が他の service に対して再利用できるので、同じく使わない。

- 宛先を An に限定する。An は自分宛てでない証明を拒否する。
- 有効期間が短く、発行元の Cernere の署名を An が検証できる。
- 閲覧、変更提案、承認のどの scope を委ねたかを含む。
- 発行元の service と Cernere の常時セッションが保たれている間だけ有効である
  ([service-transport.md](service-transport.md)「Cernere との常時セッション」)。An は自分の Cernere との
  セッションを通じて、失効していないことを確かめる。

Pf が自己申告する平文の user ID や role (要求のどの field でも) を An は認可の根拠にしない。
認証の失敗は repository の解決より前に判定し、次のように返す。

| 状況 | 応答 |
|---|---|
| Tool JWT が無い、署名不正、期限切れ | `UX_UNAUTHENTICATED` |
| 利用者 subject の証明が付いているが、署名不正、期限切れ、または宛先が An でない | `UX_UNAUTHENTICATED`。subject 無しへ読み替えて続行しない |
| 利用者 subject の証明が失効している、または An 自身の Cernere とのセッションが切れていて確かめられない | `UX_UNAUTHENTICATED`。subject 無しへ読み替えて続行しない |
| Tool JWT の scope が不足 | `UX_ACCESS_FORBIDDEN` |
| Tool JWT は有効で、利用者 subject の証明が無い | 利用者 subject 無しとして扱う。private repository は「存在の非開示」に従い `UX_REPOSITORY_UNREGISTERED` |

証明の発行方式、`serviceAuth` の資格情報の種類と scope の名前、利用者のいない要求の権限は「未確定」に
挙げる。閲覧、変更提案、承認の権限は別々に検査する。

本契約が定める operation は読取専用である。[RULE.md](../RULE.md) §1.2 の WebSocket 規約は
各サービスと Cernere の間の通信を対象とし、An と Pf の間の読取を禁じない。変更提案や承認などの
書き込みは本契約の operation に含めず、各サービスの書き込み経路の規約に従う。

## 未確定

次は本契約では未確定であり、An / Pf の実装の着手前に後続 task で確定する。

認証と認可:

- 利用者 subject の証明を Cernere が発行する方式。Cernere の一操作ごとの委譲 (有効 30 秒、一回限り、
  宛先を固定。Cernere `spec/feature/composite-operation-delegation.md`) は要件に近いが、HTTP の method、
  path、header の digest に束縛する仕様である。[サービス間 transport](service-transport.md) の要求へ
  束縛する形は Cernere 側で定める必要がある。
- `serviceAuth` の資格情報の種類と、An が要求する scope の名前。種類は
  [service-transport.md](service-transport.md) の「未確定」で決める。Tool JWT は宛先を限定する claim を
  持たず、Tool Client を発行する API が Cernere の server に無い ([FORMAT_AUTH.md](../FORMAT_AUTH.md) §1.2)。
- 利用者のいない定期検査や非同期の委託が private repository を読むための権限の与え方。利用者の
  いない呼び出しの資格情報としては Cernere の service token がある。それで読ませる repository の範囲は
  決まっていない。

読取:

- `repositoryId` を直接指定して読む要求の形。UX 参照は `repositoryId` を運ぶので、受け手が参照を
  検証するときに要る。
- 一つの文書と一つの応答の大きさの上限と、超えたときの応答。transport の `length` の上限と合わせて
  決める。決まるまでの間も、`sourceText` を切り詰めて返さない (`contentHash` と合わなくなる)。
- 文書の本文から他の文書の価値を指す記法。同じ repository の中の参照も、cross-repository の参照も
  [FORMAT_UX.md](../FORMAT_UX.md) に定めが無い。

承認:

- 承認 record を保存して照会に答える provider。An にも Pf にも、文書の版に対する承認 record は無い。
- `approval.scope` の値域、異なる scope の record が複数あるときにどれを返すか、scope が branch /
  revision を制約する場合の表現。

Pf と Cc:

- Pf が射影を frontend へ返す route と、その経路の error の形。Pf の現行の API の error は
  `{ "error": "<code>", "detail"? }` であり、本契約の envelope と形が違う。
- Pf が Cc へ委託する payload の中で UX 参照を収める key。Cc の契約が定める。

## 受け入れケース

以下は後続実装で実行するケースであり、本 PR では実行しない。

| 入力・状況 | 期待結果 |
|---|---|
| 同じ commit の同じ文書を An と Pf が読む | 6 識別子と価値 ID が一致する |
| `core.autocrlf` が異なる二つの環境で同じ commit を読む | `contentHash` が一致する。working tree の bytes を hash しない |
| LF と CRLF、BOM 有無、末尾空白のいずれかだけを変更 | `contentHash` が変わり、旧 approval は `stale` |
| `ready` の draft、承認 record 無し | 閲覧可、`unreviewed`、承認必須の委託・受け入れ不可 |
| `ready`、承認 provider 未対応 | 閲覧可、`unknown`、承認必須の委託・受け入れ不可 |
| `ready`、承認 provider の照会失敗 | 閲覧可、`unavailable` と原因診断、承認必須の行為不可 |
| legacy combined state が `draft`、原文と参照を再検証成功 | `ready + draft` に分解し、承認を推測しない |
| legacy combined state が `draft`、provider 停止で再検証不能 | cache に応じ `stale` / `unavailable`、`ready` にしない |
| 一文書に `UX-W1` が二件 | `invalid` と `duplicate_value_id` |
| 別文書に同じ `UX-W1` | 単独では異常にせず文書 ID と組で参照 |
| 新旧価値見出しの文書 | どちらも同じ抽出結果になる |
| 価値節の見出しが `##` の文書と `###` の文書 | どちらも同じ抽出結果になる |
| 価値節に table が二つある | 最初の table だけを価値として読む |
| fenced code block の中に価値節と同じ見出しと table がある | 見出しとしても table としても読まない |
| 先頭列が `**UX-W1**` | `invalid` と `invalid_value_id`。記法を剥がして受理しない |
| 価値節の見出しが無い、または節に table が無い | `invalid` と `invalid_value_section` |
| `spec/ux/` に `ux_definition` の無い `.md` | `invalid` と `invalid_frontmatter`。一覧から黙って外さない |
| `ux_definition: 2` の文書 | `invalid` と `unsupported_ux_definition`、`ux: null` |
| `status` が無い、または未知の値 | `invalid` と `invalid_frontmatter`、`authoredLifecycle: null` |
| `spec/ux/` に `.md` の symlink | `invalid` と `not_regular_file`。リンク先を読まない |
| cache の bytes が不正で、provider も停止 | `invalid`。`cache` の `source*` と `provider_unavailable` 診断で cache 由来と分かる |
| `stale` の document に、cache の版への承認 record がある | `approval` は cache の版の状態。要求した版の承認として使わない |
| 同じ identity に `approved` の後で `revoked` の record | `revoked` を返す |
| `refs/heads/main` を `branch` に指定 | その名前の branch を探し、無ければ `UX_REVISION_NOT_FOUND`。`main` へ読み替えない |
| 閲覧権限の無い repository を指す UX 参照 | 未登録の repository を指した場合と同じ応答。価値 ID の有無を示さない |
| `spec/ux/` の外の path を、未登録の repository に対して要求 | `UX_REQUEST_INVALID`。repository の解決より前に判定する |
| 要求 payload の `valueIds` と `winIds` が不一致 | `UX_REQUEST_INVALID` と `conflicting_value_id_fields`。一方を推測しない |
| `product_ux` 切れ、価値 ID 重複、repository alias 競合が同時発生 | 三診断を同時に返す |
| main の cache を feature branch として要求 | `stale`。現行版の承認・委託に使わない |
| 元文書 hash は同じだが参照先 domain spec が変更 | dependency fingerprint 不一致で `stale` |
| stale cache があり provider も停止 | stale 本文を明示表示し `provider_unavailable` も返す |
| private repository の閲覧権限無し | 未登録と区別できない `UX_REPOSITORY_UNREGISTERED`。token、local path を漏らさない |
| server credential は読取可だが利用者 subject は権限無し | 同じ `UX_REPOSITORY_UNREGISTERED`。server 権限だけで開示しない |
| Tool JWT の scope が不足 | `UX_ACCESS_FORBIDDEN`。登録済みか未登録かで応答が変わらない |
| Tool JWT は有効だが利用者 subject の証明が無い、または平文の user ID だけを付けた要求 | private repository は未登録と同じ `UX_REPOSITORY_UNREGISTERED`。本文を返さない |
| Tool JWT が無い、または期限切れの利用者 subject の証明を付けた要求 | `UX_UNAUTHENTICATED`。subject 無しとして続行しない |
| 宛先が An でない利用者 subject の証明、または転送された利用者 access token | `UX_UNAUTHENTICATED` |
| Pf と Cernere のセッションが切れる前に発行された利用者 subject の証明を、切れた後に付けた要求 | `UX_UNAUTHENTICATED`。Pf がセッションを張り直していても受理しない |
| An と Cernere のセッションが切れている間に、利用者 subject の証明を付けた要求 | `UX_UNAUTHENTICATED`。subject 無しとして続行しない |
| 競合する二候補のうち一方しか閲覧できない subject | 未登録と同じ `UX_REPOSITORY_UNREGISTERED`。閲覧できる側へ解決せず、もう一方の存在も示さない |
| provider 停止、要求 repository の cache が一件も無い | `UX_SOURCE_UNAVAILABLE`。空の成功応答にしない |
| provider 停止、cache に一部の文書だけがある | 成功応答、`listing: cache`。一覧に無い文書を `missing` と扱わない |
| provider 停止、`path` で cache にある文書と無い文書を要求 | 成功応答。cache に無い path は `missing` ではなく `unavailable` |
| provider 停止、`path` で要求した文書が一件も cache に無い | `UX_SOURCE_UNAVAILABLE` |
| provider から文書一覧は取れたが一文書の bytes だけ取得失敗 | 成功応答。その document だけ `unavailable` と `cache: null` |
| 現行取得の document と cache 由来の `stale` document が同じ応答に混在 | 各 document の `cache` で取得元を区別できる |
| UX 参照が、固定した版の文書に無い価値 ID を含む | `UX_REQUEST_INVALID` と `broken_value_reference`。その参照を落として続行しない |
| 同名だが remote が異なる二 repository を、両方閲覧できる subject が要求 | resolver は `ambiguous`、一方を推測しない |
| 非 UI の API / CLI UX | 画面定義なしで問題・価値・シナリオを返す |
| 承認 record の無い document | `approval.recordId / approverRole / approvedAt` が null。top-level に `approvalState` を置かない |
| `approved` の document | `approval` の五 field がすべて non-null |
| consumer が未知の診断 code (severity `error`) を受信 | 捨てずに error として扱い、その document を正常な入力にしない |
| consumer が未知の `readState` または `approval.state` を受信 | `ready` / `approved` に読み替えず、承認必須の行為に使わない |
| consumer が未対応の `contractVersion` を受信 | payload 全体を拒否し、読めた field だけで処理を続けない |
| 読取の要求の `params` に未知の field | `UX_REQUEST_INVALID`。黙って無視しない |
| 価値 ID を運ぶ要求に未知の field | 受け手は無視して処理できる |
| consumer が未知の `listing` を受信 | 不完全な一覧として扱い、一覧に無い文書を `missing` としない |
| `body: none` で取得 | `sourceText` と `ux.bodyMarkdown` が null、`body: none`、`contentHash` と診断は `body: full` と一致 |
| `path` に存在しない path を指定 (provider 稼働中) | その path の `missing` document を返し、空配列にしない |
| `path` に `spec/ux/` の外の file を指定 | `UX_REQUEST_INVALID`。存在、hash、本文のどれも返さない |
| `branch` 無しで `revision` だけを指定 | `UX_REQUEST_INVALID` |
| 大文字小文字だけが異なる path を要求 | 完全一致しなければ `missing`。別の文書へ読み替えない |
| `revision` が指定 `branch` から到達できない | `UX_REVISION_NOT_FOUND`。別の branch から読まない |
| 短縮 commit ID を `revision` に指定 | `UX_REQUEST_INVALID` |

## 後続所有者

An は registry resolver、raw bytes 読取、構文・参照診断、plan 供給を所有する。Pf は
`anatomiaRepo` 解決、射影、閲覧・提案・承認の権限境界を所有する。Cc は委託時の識別子と版固定、
Revisor は提出物と固定版の独立受け入れを所有する。各 repository は着手前に
Concordia の `spec/feature/task-workflow.md` §2.1 (md 正本・本文のみ) 形式の task を
その repository に新規保存する。本 PR は AIFormat の共通契約だけを変更する。

2026-12-16 時点の現物 (Anatomia `620406f`、Praeforma `36509ca`) と本契約の差は次のとおり。後続 task は
この差から始める。

| 所有者 | 本契約 | 現物 |
|---|---|---|
| An | 登録が canonical remote と既定 branch を持つ | 登録は `id / name / rootPath` などを持ち、remote と branch を持たない。remote を比べる実装が無い |
| An | 対象 revision の commit の blob を読む | 登録した root の working tree の file を読む |
| An | `documentId` は frontmatter の `id` | 汎用の parser は `x-anatomia.id` を文書 ID にし、frontmatter 直下の `id` を使わない |
| An | `contentHash` は生 bytes の SHA-256 | 改行を LF に揃えた全文の hash を持つ |
| An | 価値節の table から価値 ID を抽出する | 抽出する実装が無い。spec の構造レビューは `spec/ux/` を標準外の分類として指摘する |
| An | 要求ごとに service と利用者 subject を検証する | 共有の token を変更系の要求にだけ照合し、読取の要求は認証しない |
| Pf | `anatomiaRepo` を An に解決させる | 値を An の URL にそのまま埋め込み、解決を行わない |
| Pf | 識別子と状態を保った射影を返す | An から UX 文書を読む実装が無い |
| Pf | Cc への委託に UX 参照を含める | 委託の payload に UX 参照が無い |
| 未定 | 文書の版に対する承認 record | An にも Pf にも無い |
