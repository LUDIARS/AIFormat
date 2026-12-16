# API 連携フォーマット 独立レビュー報告 (2026-12-16)

| 項目 | 値 |
|---|---|
| 対象リポジトリ | `LUDIARS/AIFormat` |
| 第 1 段階 対象リビジョン | `f93d495`（先行修正前・独立レビュー） |
| 第 2 段階 比較対象リビジョン | `f2675c4`（PR #5・#6 マージ後の `main`） |
| レビュー実施日 | 2026-12-16 |

## 第 1 段階: 独立レビュー

### 総評

`f93d495` 時点の `spec/interface/` 3 文書は、UX 正本の所有境界・3 つの独立状態軸（読取・本文 lifecycle・版別承認）・OKF/JSON 分離という設計思想自体は妥当で明確である。しかし「An と Pf を別チームが相談せずに実装してつなぐ契約」としては、エンドポイントや応答スキーマが「例」止まりで本文と JSON 例にも重大な食い違いが多く、このまま独立実装すると確実に接続できない。特に、サービス間でのエンドユーザー認可伝播（`FORMAT_AUTH.md` との不整合）、非公開リポジトリの存在オラクルおよび cross-repository 依存先の情報漏洩、HTTP エラーと 200 応答内状態値の境界矛盾、要求に存在しない入力を前提とした検証・状態の定義は実装前に解消が必須である。また `FORMAT_SPEC.md` §5 も `interface/` 文書が満たすべき契約要件を十分に規定していない。

### 指摘

| # | 重大度 | ファイル:行 | 問題 | 起きること | 修正案 |
|---|---|---|---|---|---|
| 1 | 重大 | `spec/interface/ux-reference-read-contract.md:105-107, 148-153` | 本文が規定する `cache` の `sourceContentHash / requestedBranch / requestedRevision` が JSON 例から欠落しており、さらに複数文書を返す `documents[]` に対して `cache` が top-level に置かれているため `sourceContentHash` や `dependencyFingerprints[]` がどの文書に対応するのか定まらない。 | An は top-level `cache` に 4 項目だけを返し、Pf は `requestedBranch` / 文書単位 `sourceContentHash` を期待して freshness 判定や型検証で失敗する。複数文書のうち 1 件だけ依存先が変わった場合に全件 `stale` か個別 `stale` かも食い違う。 | `cache`（または `snapshot`）の必須・省略可能フィールドを本文と JSON 例で完全一致させ、`requestedBranch / requestedRevision` と `sourceBranch / sourceRevision` は top-level に、文書固有の `sourceContentHash`・`dependencyFingerprints[]` は各 `documents[]` 要素（または文書参照キー付き構造）に配置を明記する。 |
| 2 | 重大 | `spec/interface/ux-reference-read-contract.md:80-92, 129, 158-165` | 承認情報の本文記述（`approvalState` / `approvalScope`、`approverRole / approvedAt / recordId`、`branch / revision` 来歴）と JSON 例（`approval: { state, scope, recordId }`）が一致していない。また `approval.scope` の許容値（`"document"` 以外で branch/revision を制約する形式）が未定義で、非 `ready` 文書における `authoredLifecycle`・`approval`・`valueIds` の null／省略規約も記載されていない。 | An と Pf でフィールド名（flat か nested か）、未承認時の `approverRole`/`approvedAt` の有無（`null` か省略か）、`scope` の解釈、`missing`/`invalid` 時の `approval` 構造が食い違い、デシリアライズや承認ゲート判定が破綻する。 | `approval` オブジェクトの全フィールド（`state`, `scope`, `recordId`, `approverRole`, `approvedAt`, `branch`, `revision` 等）の型・nullable 規則、`scope` の値域 enum/構造、および各 `readState` における `authoredLifecycle`/`approval`/`valueIds` の必須・null 規約を規範表と JSON 例の両方に揃える。 |
| 3 | 重大 | `spec/interface/ux-reference-read-contract.md:132-145, 213`（関連: `spec/interface/core-domain-ux-consumers.md:37, 70`, `FORMAT_UX.md:29-42`） | `ux` オブジェクトのスキーマが本文で未定義のまま JSON 例だけに現れている。`FORMAT_UX.md` の `service`/`owner` が抜け、frontmatter の `snake_case`（`ux_scope`, `product_ux`）から `camelCase` への写像も未明記。さらに `core-domain-ux-consumers.md:37,70` や本契約 L213 が要求する「問題・制約・シナリオ」が構造化フィールドに無く `bodyMarkdown` 任せで、`values[]`（`statement / criteria / evidence / status`）と Markdown テーブル列（旧見出し含む）の対応規則も無い。 | An が `bodyMarkdown` のみ返す一方、Pf が問題・制約・シナリオの構造化フィールドや `service`/`owner` を期待して欠落する。またテーブル列見出しの差異で `values[]` のフィールド割当がチーム間で食い違う。 | `ux` オブジェクトの規範スキーマ（frontmatter 写像、`values[]` の列位置または見出し対応規則、問題・制約・シナリオを構造化するか `bodyMarkdown` からの抽出責務をどちらが持つか）を本文に明記し、`core-domain-ux-consumers.md` と整合させる。 |
| 4 | 重大 | `spec/interface/ux-reference-read-contract.md:100-103, 146, 177, 206` | `diagnostics[]` が 200 応答の JSON 例では `documents[i]` 内にしか存在せず top-level に無いため、repository alias 競合・文書間 `documentId` 重複・`provider_unavailable` 等の repo 単位診断の格納先が無い。また `severity` の許容値（`error`/`warning` 等）が未定義で、`product_ux` 参照切れ・`specRefs` 片方向・重複文書 ID・UTF-8 不正・frontmatter 不正等の診断 `code` 名も定義されていない。 | L206 の同時 3 診断を返そうとしても格納場所が合わず、Pf は未知の `severity` やバラバラな診断 `code` を解釈できない。 | 200 応答の top-level にも `diagnostics[]` を定義し（文書単位と repo 単位の配置基準を明記）、`severity` の列挙値・必須フィールド（必要なら `message`, `repositoryId?`）・全診断 `code` 一覧を表で確定する。 |
| 5 | 重大 | `spec/interface/ux-reference-read-contract.md:115-117, 168-172` | An/Pf のエンドポイント URL が「例えば…後続 task で照合する」と非規範例に留まり、Pf 側応答スキーマも「識別子と状態を失わない射影」とのみ記載で具体構造が無い。また Pf が `anatomiaRepo` を An の正規登録と照合するための An 側照会 API、承認 provider への照会 API、および `branch`・`revision` の省略／同時指定で `revision` が `branch` に属さない場合の挙動も未定義。 | 二つのチームが文書だけを読んでも URL パス・クエリ契約・Pf の JSON 応答形・`branch`+`revision` 不一致時のエラー判定を揃えられず、結合不能になる。 | 実装前に確定すべき v1 エンドポイント（パス・メソッド・クエリ定義・`branch`/`revision` 組合せ規則）、Pf 応答の明示スキーマ、および An registry / 承認 provider との最小契約を規範仕様として確定する（未確定項目は実装着手ブロック条件として明示）。 |
| 6 | 重大 | `spec/interface/ux-reference-read-contract.md:51-54, 116, 162-163, 169, 205`（関連: `spec/feature/ux-value-dialogue.md:73-99`） | 要求と応答の対応が切れている。(a) `valueIds` と旧 `winIds` の不一致で 422 `UX_REQUEST_INVALID` + `conflicting_value_id_fields` を返す規定があるが、本契約のエンドポイントはいずれも `branch`/`revision` のみの GET であり `valueIds`/`winIds` を受け取る要求が存在しない（逆に `valueIds` を受ける `ux-value-dialogue.md:87` には `winIds` 互換も共通エラー envelope も未記載）。(b) L162-163 は「要求 path が無い `missing` document」を規定するが、`path` / `documentId` を指定する要求パラメータが無い。 | 実装側が「どの API に `winIds` 検証や `path` 指定 `missing` を実装するのか」を各自推測し、不要なクエリ追加や未実装のまま放置が起きる。また `valueIds`/`winIds` の比較が順序依存か集合一致かも食い違う。 | 単一文書／複数 `path` 指定読取（または `spec/ux/product.md` 等の期待 path 欠落を `missing` とする条件）と、`valueIds`/`winIds` を受理する対象エンドポイント（対話 API や委託 API 含む）・順序無視の集合比較規則を明確に対応付ける。 |
| 7 | 重大 | `spec/interface/ux-reference-read-contract.md:60-66, 111, 163-166, 170-171, 180-182, 206, 209-212` | HTTP エラー応答と HTTP 200 内の状態値の境界が複数箇所で矛盾・二通り解釈できる。(a) Pf の `repositoryResolution`（`resolved / ambiguous / unregistered / forbidden`）を 200 応答に載せるのか、L180-182 の 409/404/403 エラー envelope として返すのか矛盾し、さらに L206 は alias 競合と文書診断を同時返却するよう要求する。(b) 権限失敗や provider 障害で 403/503 を返すのか、200 内の `readState: unavailable` を返すのか境界が曖昧。(c) 単一 enum の `readState` に優先順位が無く、`stale` キャッシュが `invalid` な場合や、文書間参照切れ／`specRefs` 片方向時にどの文書を `invalid` とするかが定まらない。 | An が 503 を返す場面で Pf が 200 + `unavailable` を期待する、あるいは Pf が `ambiguous` を 200 で返して呼び出し側が成功と誤認するなど、異常系で必ず食い違う。 | (a) repo 解決失敗は HTTP 4xx エラー envelope に統一するか（その場合 L206 の alias 競合は警告レベルの非曖昧 alias に限定）、`repositoryResolution` の適用場面を一意化。(b) リクエスト全体失敗（403/503/404）と文書単位失敗（200 内 `missing`/`invalid`/`unavailable`）の判定表を明記。(c) `readState` の優先順位と、参照先／`specRefs` 不整合時に `invalid` となる対象文書を定義する。 |
| 8 | 重大 | `spec/interface/ux-reference-read-contract.md:174-182`（関連: `FORMAT_AUTH.md:221, 231, 451`, `RULE.md:139-140`） | 共通エラー一覧に **HTTP 401（未認証）が欠落**しており、さらにエラー envelope が `{ error: { code, message, retryable, diagnostics } }`（object）であるのに対し、`FORMAT_AUTH.md:231,451` は `body.error` を文字列（`{ error: "Unauthorized" }`）前提としている。 | 期限切れ・未提示トークンに対し 403 が返ると `FORMAT_AUTH.md:221` の 401 自動リフレッシュが動作しない。また `FORMAT_AUTH.md:231` の共通フロントエンド `request()` が `{ error: {...} }` を `Error("[object Object]")` として潰す。 | 401（例: `UX_UNAUTHENTICATED`）を必須エラーに追加し、トークン未提示／失効（401）と認可不足（403）を明確に分離する。あわせて `FORMAT_AUTH.md` とエラー envelope 形式を整合させる（object 形式へ統一または読取対応を明記）。 |
| 9 | 重大 | `spec/interface/ux-reference-read-contract.md:185-187`（関連: `FORMAT_AUTH.md:10-95, 495-503`, `RULE.md:9, 31`） | Pf→An 間のユーザー認可方式が「An が認可」と「Pf が事前認可証跡を渡す」の 2 案併記のまま未決定で、改ざん不能な `subject`・`scope` 伝播の wire 形式も未定義。さらに前提の `FORMAT_AUTH.md` §1 の Tool Client JWT は `{ sub: tool_client.id, owner, scopes }` しか持たずエンドユーザー `subject` を運べない（`X-User-Id` ヘッダは `FORMAT_AUTH.md:495-503` で開発環境限定・本番無効）。また `RULE.md:9,31` は `/auth` 以外の REST を禁止し WebSocket セッション経由を命じているが、本契約・`ux-value-dialogue.md`・`FORMAT_AUTH.md` は REST API を前提として矛盾している。 | An と Pf でサービス間認証が繋がらないか、一方が未署名のユーザー ID ヘッダを信頼して権限昇格脆弱性を生む。また `RULE.md` 準拠を厳格に解したチームと REST 実装チームで通信プロトコル自体が割れる。 | サービス間でのユーザー委任方式を 1 方式に確定し（例: Cernere の Token Exchange / 署名付き acting-subject assertion、またはエンドユーザー JWT + Tool Client 認証の併用）、ヘッダ・クレーム・権限 scope 名（読取／提案／承認）を規定する。あわせて `RULE.md` §1.2 の REST/WebSocket 適用範囲との関係を明記する。 |
| 10 | 重大 | `spec/interface/ux-reference-read-contract.md:168-171, 180-182, 210-211` | 認可検査とリポジトリ存在・曖昧性・revision 解決の評価順序が定義されていない。未登録が 404 (`UX_REPOSITORY_UNREGISTERED`)、登録競合が 409 (`UX_REPOSITORY_AMBIGUOUS`)、権限不足が 403 (`UX_ACCESS_FORBIDDEN`) と異なるコードを返す設計のため、L168 の記述どおり解決を先に走らせると、権限のない利用者が非公開リポジトリの存在・重複登録の有無・ブランチ/コミット存在をステータス差から判別できる（存在オラクル）。 | 権限を持たない認証済み利用者が、任意の `anatomiaRepo` / `projectId` や `revision` を総当たりして非公開リポジトリや未公開作業の存在を推測できてしまう（L210 の「存在詳細を漏らさない」に反する）。 | 評価順を「認証 (401) → 認可」優先とし、非公開リポジトリへの未認可アクセスは未登録と区別できない同一応答（例: 404 または 403 統一、詳細・`ambiguous`・`revision` 情報を返さない）とする方針を明文化する。 |
| 11 | 重大 | `spec/interface/ux-reference-read-contract.md:48, 102, 107` | cross-repository 参照（`{ repositoryId, documentId, valueId }`）と `dependencyFingerprints[]`・`diagnostics[].relatedPath` において、参照先リポジトリに対する利用者の閲覧認可検査が規定されていない。 | 閲覧可能な repo A が非公開 repo B を参照している場合、An が server-side credential で repo B を解決して `dependencyFingerprints`（`path`, `documentId`, `contentHash`）や参照切れ診断を返すと、権限の無い利用者に非公開 repo B のファイルパス・文書 ID・更新有無が漏洩する。 | cross-repository 参照の解決・fingerprint 生成・診断出力のすべてで呼び出し元 subject の参照先 repo 閲覧権限を検証し、権限が無ければ参照先の `path`/`documentId`/`contentHash` を秘匿して権限不足として扱う規則を追加する。 |
| 12 | 重大 | `spec/interface/ux-reference-read-contract.md:35-39, 184` | L36 は Pf の `anatomiaRepo` resolver が「正規登録の ID、canonical remote、解決済み root」を照合すると定めるが、L38-39 と L184 は非公開リポジトリの `local path` / `local root` を Pf へ渡してはならないと禁止しており自己矛盾している。さらに `canonical remote` の正規化規則（HTTPS/SSH、`.git` 末尾、大小文字）も未定義。 | Pf が解決済み root を取得できず仕様どおり実装できないか、逆に An が local path を Pf へ返して秘匿要件を破る。また同じ GitHub リポジトリを `https://...` と `git@...` で登録した際に `ambiguous` 判定が割れる。 | `解決済み root` の照合は An 内部（server-side）の責務に限定し、Pf へは正規化済み `repositoryId` と安全な公開識別情報のみ渡す形に整理する。`canonical remote` の正規化規則も明文化する。 |
| 13 | 重大 | `spec/interface/ux-reference-read-contract.md:26-31, 122, 151, 195-196` | (a) `contentHash` の対象となる「生 UTF-8 bytes」を Git commit tree の blob から読むのか、チェックアウト済み working tree から読むのか明記されていない。(b) `revision` の表現形式が未規定で、JSON 例（L122, L151）および `ux-value-dialogue.md:85` は 6 桁の短縮ハッシュ `"abc123"` を例示している。 | (a) Windows (`core.autocrlf=true`) で working tree を読んだ側と git blob を読んだ側で LF/CRLF が変わり、同一 commit なのに `contentHash` が一致せず承認が常に `stale` になる。(b) 40 桁完全 SHA と短縮 SHA の文字列比較が失敗する。 | `contentHash` は必ず指定 `revision` の Git blob 生バイト列（smudge/CRLF 変換なし）から算出すること、`revision` 応答は常に完全な小文字 hex commit SHA（40 桁 SHA-1 / 64 桁 SHA-256）とすること、要求側での短縮 SHA／シンボリック参照の可否を明記する。 |
| 14 | 重大 | `spec/interface/ux-reference-read-contract.md:43-48`（関連: `FORMAT_UX.md:46, 60-68`） | 価値 ID の抽出規則が粗く、見出しレベル（`###` 固定か任意レベルか）、見出し欠落／新旧両見出し併存、節内の複数テーブルやコードブロック内の疑似テーブル、セル内のインライン記法（`` `UX-W1` `` 等）の扱いが未定義。さらに `{ documentId, valueId }` や cross-repo 参照を Markdown 本文中にどう記述して抽出するかの構文が `FORMAT_UX.md` 含めどこにも定義されていない。 | 独立実装したパーサ間で同じ文書から抽出される `valueIds` や `invalid_value_id` / `broken_value_reference` の判定が一致しない。特に cross-repo 参照は `FORMAT_UX.md:46` が repo 内相対パスのみを想定しており構文自体が存在しない。 | Markdown AST ベースの抽出規則（対象見出しレベル、最初のテーブルのみか全テーブルか、コードブロック除外、インラインコードの扱い、節欠落時の診断）と、他文書・他 repo の価値 ID 参照記法を `FORMAT_UX.md` と本契約で一貫定義する。 |
| 15 | 重大 | `spec/interface/core-domain-ux-consumers.md:35`（関連: `spec/interface/ux-reference-read-contract.md:58-72`, `FORMAT_UX.md:25, 33`） | `core-domain-ux-consumers.md:35` は An が `spec/ux/` を対象とし `ux_definition: 1` を検出すると定めるが、正本である `ux-reference-read-contract.md` に探索ディレクトリ規則と `ux_definition` 版検証の記述が欠落している。`spec/ux/` 配下に `ux_definition` が無いファイル（README 等）や未対応の `ux_definition: 2` がある場合にスキップするか `invalid` にするかが不明。 | An が `spec/ux/README.md` を `invalid` として返す一方で Pf は無視を想定する、あるいは `ux_definition: 2` を誤って v1 として解釈・破損する。 | 対象ファイル列挙規則（`spec/ux/**/*.md` 等、`ux_definition` 無しファイルの扱い）と、未対応 `ux_definition` 版に対する `readState: invalid` + 専用診断コードを `ux-reference-read-contract.md` に明記する。 |
| 16 | 重大 | `FORMAT_AUTH.md:166-183, 288-296, 425, 441, 523`（前提文書・連携安全性） | 認証の前提文書自体に連携安全性上の問題がある。(a) OAuth コールバックで `accessToken` と 30 日有効な `refreshToken` を URL クエリパラメータで渡している。(b) 両トークンを `localStorage` に保存している。(c) 対称鍵 `JWT_SECRET` を全バックエンドサービスへ配布する設計になっている。(d) §1.5 `ServiceAuth` 例が平文 `http://` を使い、§1.4 必須の指数バックオフ再試行（最大 3 回）も 401 時の再取得も未実装。 | URL クエリのトークンがブラウザ履歴・プロキシ／アクセスログ・`Referer` へ漏洩し、XSS で `localStorage` の長期リフレッシュトークンが奪取される。さらに任意の 1 サービス侵害で `JWT_SECRET` が露出し、全サービス宛ての任意ユーザー JWT を偽造できる。 | OAuth コールバックは短命の認可コード／ワンタイム交換方式（＋`HttpOnly; Secure; SameSite` Cookie 等）へ改め、サービス側の JWT 検証は非対称公開鍵（JWKS）または Cernere イントロスペクションに統一し、サービス間通信の TLS 要件とリトライ実装例を整合させる。 |
| 17 | 中 | `spec/interface/ux-reference-read-contract.md:121, 177` | `contractVersion: 1` が応答 JSON 例にあるだけで、クライアントからの要求・交渉方法、非対応版受信時のエラーコード、後方互換のための未知フィールド無視規則が未定義。またエラー envelope の `retryable` フラグを各エラーコードで `true`/`false` どちらにするかも未規定。 | 将来の v2 移行時に古いクライアントが破壊的変更を黙って誤解釈するか、逆に v1 内の任意フィールド追加で厳格なクライアントが落ちる。`retryable` の扱いも実装者任せになりリトライ嵐や即失敗が起きる。 | URL `/v1/` と `contractVersion` の対応、未知フィールドの扱い（読取側は ignore）、非対応版時のエラー、およびエラーコード別の `retryable` 既定値表を追加する。 |
| 18 | 中 | `spec/interface/ux-reference-read-contract.md:105-111, 123-147, 207` | 規模・運用・キャッシュ挙動が未整備。(a) 全件返却で `sourceText` と `bodyMarkdown` に同一本文を二重格納しており、ページネーション・フィルタ・本文省略オプション・ファイルサイズ上限が無い。(b) `revision` 省略の可変 `branch` 要求でいつ最新 HEAD を確認するか（TTL か都度照会か）と、複数文書の一部だけ取得失敗／依存先 provider タイムアウト時の扱いが未定義。(c) L207 は別 branch (`main`) のキャッシュを `feature` 要求へ `stale` として返す仕様だが、応答に `requestedBranch` が無いため別ブランチ内容の誤表示を招きやすい。 | 文書数やサイズ増大で応答遅延・メモリ逼迫が起きる。キャッシュ確認方針の違いにより同じ状況で片方は `ready`、片方は `stale` を返す。別 branch のキャッシュを誤って現行 branch の内容として扱う危険がある。 | ページネーションまたは取得上限・`includeSource` 等の射影オプション・サイズ上限超過時の診断を定義し、可変 `branch` の freshness 検証方針と、異 branch キャッシュを返す場合の `requestedBranch` 明示（または異 branch 時は `unavailable` とする境界）を明確化する。 |
| 19 | 中 | `spec/interface/ux-reference-read-contract.md:24-27, 77-78, 86-96`（関連: `FORMAT_UX.md:46`） | 識別子と状態の境界細部が未規定。(a) `path` の `./`・重複スラッシュ・Windows/Linux の大小文字差・repo 内 symlink の扱い（`FORMAT_UX.md:46` は全 symlink 禁止にも読める）。(b) `branch` の `refs/heads/` 正規化と detached HEAD 時の表現。(c) `documentId` の文字種・空文字・大小文字一意性規則。(d) 複数承認レコード存在時の選定規則、および `readState: stale`（キャッシュ側 hash と旧承認が一致）のとき `approval.state` を `approved` のままにするか `stale` に落とすか。(e) frontmatter `status: approved` 互換写像時に `readState` が `ready` か `invalid` か、未知/欠落 `status` の扱い。 | OS 差（Windows/Linux）や履歴付き承認データで両チームの判定結果が微妙に食い違い、デバッグ困難なバグや誤承認判定を生む。 | `path` 正規化・全 symlink 禁止（または解決規則）・大小文字厳密一致、`branch` 短縮名統一、`documentId` 構文規則、承認レコードの最新選定および `readState != ready` 時の `approval.state` 規則、`status` 欠落／未知時の挙動を明文化する。 |
| 20 | 中 | `spec/interface/praeforma-save-format.md:30-31, 54-57, 71, 79-80`（関連: `spec/interface/core-domain-ux-consumers.md:16, 57`, `spec/feature/ux-value-dialogue.md:79-86, 133`, `FORMAT_UX.md:95-96`） | 文書間の整合漏れ。(a) `praeforma-save-format.md:30-31,79-80` は構造 JSON の取得・版識別・承認を `ux-reference-read-contract.md` に委ねているが、読取契約は frontmatter 付き Markdown のみ想定で構造 JSON や OKF+JSON 複数ファイル間の整合（L71）を扱えない。(b) `core-domain-ux-consumers.md:16` は 4 識別子、読取契約 L19-28 は 6 識別子、L195 は「4識別子、revision」（`branch` 欠落）と表記が揺れている。(c) `ux-value-dialogue.md:79-86` は flat な `document` 6 項目と用語 `unapproved`（L133）を使い、読取契約（nested `repository` + `documents[]`、`unreviewed`）とズレている。(d) `FORMAT_UX.md:95` の承認紐付け項目に `repositoryId` / `approvalScope` / 依存 fingerprint が抜けている。 | Pf が構造 JSON まで同じ API で読める前提で設計して詰まる、あるいは対話 API・承認 UI で用語とペイロード構造の変換ミスが起きる。 | `praeforma-save-format.md` で JSON 構造データの読取・承認が別契約（または読取契約の拡張）であることを明記し、全 4 文書＋`FORMAT_UX.md` で 6 識別子・`document` 参照構造・承認状態語彙（`unapproved` を廃し `unreviewed` 等へ統一）・承認紐付け要素を揃える。 |
| 21 | 中 | `FORMAT_SPEC.md:84-93, 199-216` | `FORMAT_SPEC.md` §5 (`interface/`) が 4 箇条の概略のみで、個別 interface 文書が従うべき共通規約（規範状態 `planned` vs 確定、型・nullable・enum の厳密記述、共通エラー envelope と 401/403/404 存在秘匿原則、`FORMAT_AUTH.md` 参照とサービス間ユーザー委任、版交渉・互換性、ページネーション・上限・再試行、識別子正規化、ファイル形式契約の要件）を定めていない。また §11 も「存在」と「実装乖離なし」のみで、独立実装可能性や `status: planned` 文書の扱いを確認できない。 | 今回の `ux-reference-read-contract.md` のように、例示止まり・認証境界曖昧・エラー形式不統一な interface 文書が他サービスでも量産され、実装時に毎回手戻りが発生する。 | §5 に `interface/` 必須セクションチェックリスト（規範範囲と `status`、データ型/nullable/enum、共通エラーと 401/403 秘匿、認証・認可と `FORMAT_AUTH.md` 参照、版と互換性、規模/再試行/キャッシュ、識別子正規化）を追記し、§11 にも契約の実装可能性基準を追加する。 |

### 観点ごとの確認

1. **本文と例の一致**: 指摘 #1, #2, #3, #4
2. **用語と命名**: 指摘 #2, #3, #5, #20
3. **状態と応答の境界**: 指摘 #7, #8, #19
4. **要求と応答の対応**: 指摘 #5, #6, #15
5. **認証・認可と情報の開示**: 指摘 #8, #9, #10, #11, #12, #16
6. **版と互換性**: 指摘 #15, #17
7. **規模と運用**: 指摘 #17, #18
8. **識別子の厳密さ**: 指摘 #12, #13, #14, #19
9. **文書間の整合**: 指摘 #3, #6, #8, #9, #15, #20
10. **書式の正本として十分か**: 指摘 #21

※ 未確認箇所: `FORMAT_SPEC.md:215` から参照される `common/REVIEW_QUALITY.md` §3、および `FORMAT_UX.md:110` から参照される `examples/core-domain-task/` は指示書の対象一覧外のため未確認。

---

## 第 2 段階: 先行修正の評価

先行修正（PR #5 `1d4f598`、PR #6 `f2675c4`）は `spec/interface/ux-reference-read-contract.md` の 1 ファイルのみを対象に +238 / -22 行を変更している。`cache` の文書単位化・診断コード表・top-level `diagnostics[]`・HTTP 200 vs 503 境界・401 追加・存在非開示方針・`contractVersion` 互換表・`path`/`branch`/`revision` 解決規則といった中核論点は的確に改善された一方、他ファイルとの整合やセキュリティ／境界条件の見落とし・新たな矛盾も残っている。

### 見落とし

第 1 段階の指摘 21 件のうち、先行修正で未対応または部分対応に留まった項目は次のとおり。

- **完全に見落とし（未着手）**:
  - **#3 (`ux` ペイロード構造不足)**: `ux` の規範スキーマ、`values[]` の Markdown テーブル列写像、`FORMAT_UX.md` の `service`/`owner`、および「問題・制約・シナリオ」の構造化有無が未対応のまま（`f2675c4:188-201, 417`）。
  - **#11 (cross-repository 依存先の認可・情報漏洩)**: `f2675c4:340-354` の「存在の非開示」は要求対象 repository のみ扱い、閲覧可能な repo A が非公開 repo B を参照した際の `dependencyFingerprints[]`・`diagnostics[].relatedPath`・`broken_value_reference` による repo B 情報の漏洩対策が完全に抜けている。
  - **#12 (Pf resolver の `解決済み root` 矛盾と `canonical remote` 正規化)**: `f2675c4:52-56`（Pf が解決済み root を照合）と `f2675c4:358-359`（Pf へ local root を渡さない）の自己矛盾、および remote URL 正規化規則の欠如が未修正。
  - **#14 (価値 ID テーブル抽出規則と cross-repo 参照 Markdown 記法)**: 見出しレベル・コードブロック内テーブル・インライン記法（`` `UX-W1` ``）・節欠落時の扱い、および Markdown 本文から他文書・他 repo の価値参照を抽出する構文が未定義のまま。
  - **#15 (`spec/ux/` 走査条件と `ux_definition: 1` 版検証)**: `spec/ux/` の列挙範囲、`ux_definition` 無しファイル（README 等）と未知版（`ux_definition: 2`）の扱いが依然欠落。
  - **#16 (`FORMAT_AUTH.md` の連携安全性)**: URL クエリでのトークン受け渡し、`localStorage` 保存、共有対称 `JWT_SECRET`、`ServiceAuth` 例の平文 HTTP／リトライ未実装はいずれも未対応。
  - **#20 (文書間整合)**: 1 ファイルのみの修正のため、`praeforma-save-format.md` の構造 JSON 非対応、`core-domain-ux-consumers.md:16,57` の 4 識別子・flat `approvalState`、`ux-reference-read-contract.md:390` の「4識別子、revision」、`ux-value-dialogue.md:133` の `unapproved`、`FORMAT_UX.md:95` の承認紐付け項目不足がすべて残存。
  - **#21 (`FORMAT_SPEC.md` §5・§11)**: `interface/` 書式正本としての必須事項不足が未対応。
- **部分対応に留まる見落とし**:
  - **#2 (`approval` と非 `ready` 時の nullable)**: 5 フィールドと record 有無による null 規約は追加されたが（`f2675c4:111-123`）、(1) `approval.scope` の許容値/構造、(2) 本文 L103-104 の `branch`/`revision` 来歴の wire 表現、(3) `missing`/`invalid`/`unavailable` 文書での `authoredLifecycle`/`approval`/`valueIds` の null・省略規約が依然未定義。
  - **#4 (`diagnostics[]`)**: 主要 13 コードと `severity` は整備されたが、cross-repo 用 `repositoryId?`、承認 provider 照会失敗時の専用診断コード（L394 の「原因診断」）、`ux_definition` 不正や symlink 違反の診断コードが未定義。
  - **#5, #9 (規範エンドポイント・header 名・scope 名の先送り)**: An/Pf エンドポイント URL・Pf 応答 JSON スキーマ・An registry 照会 API・承認 provider API に加え、新設の「利用者 token 用 header 名」「Tool scope 名」まで後続 task に先送りされたまま（`f2675c4:173, 295-296, 377`）。また `ux-value-dialogue.md` の書き込み POST と `RULE.md` §1.2 の関係も未整理。
  - **#7 (境界矛盾の残存)**: 200 vs 503 は整理されたが、`repositoryResolution` と HTTP 404/409 の矛盾、`readState: unavailable` 説明に残る「権限」（`f2675c4:82, 233`）、および単一 `readState` の優先順位（例: `stale` かつ `invalid`）が未解消。
  - **#8 (エラー envelope 不整合)**: 401 は追加されたが `FORMAT_AUTH.md:231,451` との object vs string 矛盾は未修正。
  - **#13 (`contentHash` の取得元)**: `revision` 完全 SHA は規定されたが、`contentHash` を working tree ではなく Git blob から算出する規定（Windows `autocrlf` 回避）が明記されていない。
  - **#17 (`retryable`)**: エラーコード別の `retryable` 規約が依然未定義。
  - **#18, #19 (キャッシュ・細部)**: 文書サイズ上限、可変 `branch` の freshness 検証契機、repo 内 symlink、`branch` の `refs/heads/` 正規化・detached HEAD、`documentId` 構文、複数承認レコード選定、`readState: stale` 時の `approval.state`、`status` 欠落／未知時の扱いが未定義。

### 修正の誤り

先行修正が新しく持ち込んだ矛盾・曖昧さ・セキュリティ上の穴は次の 7 点である。

1. **`path=<path>` に `spec/ux/` 配下への制限が無く、任意ファイル読取を許す (`f2675c4:33-36, 231-232, 260`)**
   - `path` の検証は先頭 `/`・空 segment・`.`/`..`・`\` の拒否だけであり、UX 文書ディレクトリ（`spec/ux/`）外への指定を禁じていない。さらに `invalid` 文書でも UTF-8 decode 可能なら `sourceText` を返す規定（L231-232）があるため、`?path=package.json` や機密設定ファイルを指定すると `readState: invalid` として生本文 `sourceText` を取得できてしまう。
2. **`listing: cache` かつ `repository.revision: null` のときページネーションが破綻する (`f2675c4:252, 269-270`)**
   - L252 は provider 停止で branch 未解決の場合に `repository.revision` を `null` とするが、L269-270 は 2 ページ目以降の要求に最初の応答の `repository.revision` を `revision` クエリへ指定することを必須とし、不一致や非 commit ID 形式を 422 で拒否する（L48, L270）。キャッシュ件数が `limit` を超えると 2 ページ目が絶対に取得できない。
3. **`listing: cache` 時に `path=<path>` を指定した場合の `missing` vs `unavailable` が矛盾する (`f2675c4:250-251, 260`)**
   - L250-251 は「`listing: cache` のときは一覧に無いことを `missing` と解釈しない」とする一方、L260 は「`path=<path>` で存在しない path は `missing` の document として返す」と無条件に定めており、provider 停止中にキャッシュ未登録の path を要求した場合に `missing` か `unavailable` かが矛盾する。
4. **「閲覧可能な候補が 1 件だけなら競合でもそこへ解決する」規則によるサイレント誤解決 (`f2675c4:347-349, 410`)**
   - 同名／同一 alias に公開 repo A と非公開 repo B が登録されている場合、repo B の権限が無い利用者が repo B のつもりで要求すると警告なしで repo A へ解決され、後日 repo B の権限が付与された瞬間に同じ要求が 409 `UX_REPOSITORY_AMBIGUOUS` で壊れる。さらに元の契約の「複数登録・同名異 remote は推測せず判定不能にする」（`f2675c4:53-55`）とも衝突し、意図しない別リポジトリの UX 契約を返してしまう危険がある。
5. **読取専用契約の中で発生し得ない「承認 scope 要求による 403」を受け入れケースに追加した (`f2675c4:351-353, 380-382, 407`)**
   - L380-382 で「本契約の endpoint は読取専用であり、変更提案や承認の書き込みは含めない」と明言した直後に、受け入れケース L407 で「閲覧権限はあるが承認権限の無い subject が承認 scope を要求 → 403」を要求している。読取 GET に承認 scope を要求する手段が無く、元の `winIds` と同じ「要求の無い応答仕様」を再発させている。
6. **`repositoryResolution: forbidden` の死文化と HTTP エラーとの二重表現 (`f2675c4:294-295, 353-354`)**
   - L353-354 で「閲覧権限の無い subject には `forbidden` ではなく `unregistered` を返す」とした結果、Tool JWT scope 不足は resolver 実行前に 403 で弾かれるため（L351-352）、L295 に残る `repositoryResolution` の `forbidden` 値がいつ返るのか不明になった。また `unregistered` / `ambiguous` を HTTP 200 の `repositoryResolution` で返すのか HTTP 404/409 のエラー envelope で返すのかの矛盾も残ったままである。
7. **生エンドユーザー access token の別 header 転送に伴う権限横展開・非対話処理の破綻 (`f2675c4:362-376`)**
   - `FORMAT_AUTH.md` §2.2 のユーザー JWT には `aud`（対象サービス限定）クレームが無いため、生の access token を Pf→An へ転送すると、侵害された下流サービスがそのトークンを他サービスへ無制限に使い回せる。さらにユーザー access token の有効期限は 60 分のため、バックグラウンドの定期検査や非同期委託では利用者 token が無く L375 により全非公開 repo が 404 となり運用が詰まる。
   - 補足: `f2675c4:146` と `325-327` で、`uxReferences` の `broken_value_reference` が HTTP 422 の `error.diagnostics[]` なのか HTTP 200 の top-level `diagnostics[]` なのかも曖昧なまま残っている。

### 過剰な設計

元の文書から直接導けない新要素について、必要性および An / Pf 実装への過度な拘束の有無を評価する。

| 追加要素 (`f2675c4` 箇所) | 判定 | 理由 |
|---|---|---|
| `limit=<n>&cursor=<cursor>`、`nextCursor`、`path` の bytes 昇順、`cursor` の revision/query 厳密バインド (`f2675c4:215, 262, 269-271`) | **過剰** | `spec/ux/` はプロダクト 1 件＋コアドメイン数件（`FORMAT_UX.md:11-12`）であり、通信量の主因は文書数ではなく `sourceText` と `bodyMarkdown` の二重返却である。v1 で全実装に cursor 暗号化/バインド検証と bytes 昇順ページングを強制するのは過剰で、上述の `listing: cache` 時の破綻も招いている。`body=none` と `path` 絞り込みで十分であり、ページングは将来拡張にすべき。 |
| Cc 委託ペイロードのトップレベル構造 `{"uxReferences": [...]}` (`f2675c4:305-327`) | **過剰（スコープ逸脱）** | `valueIds`/`winIds` の受け皿を明示する意図は妥当だが、本契約（UX 参照読取契約）で Cc 委託 API のトップレベルキー名 `uxReferences` まで固定すると後続 Pf/Cc 設計を不必要に縛る。共通型（`document` 参照 + `valueIds`/`winIds` 整合規則）の定義に留め、委託 envelope 構造は Cc 側契約に委ねるべき。 |
| 要求 payload の未知 field 一律 422 拒否と、`listing`/`body` 含む 6 enum すべての値追加を非互換扱い (`f2675c4:283, 288-289`) | **過剰** | 安全性に直結する `readState` / `approval.state` の未知値を安全側へ倒す規則（L286-287）は妥当だが、`listing` や `body` への値追加（例: `body=summary`）まで major version up を強制し、要求側 JSON の未知任意フィールドも一律 422 拒否すると、Pf と An の段階的デプロイ（クライアント先行展開）が毎回壊れる。 |
| `repository.listing` (`provider / cache`) (`f2675c4:178, 240-252`) | **やや過剰** | 空の 200 と 503・部分キャッシュの区別自体は必要だが、`path=` 指定時は `listing: provider` でも「一覧ではない」(L272) という例外を抱え、値追加不可の固定 enum として top-level を複雑化させている。より単純な `isComplete` 相当の表現で足りる。 |
| `body=none` クエリと top-level `body` (`f2675c4:214, 261, 264-267`) | **必要（妥当）** | `sourceText` と `bodyMarkdown` の重複返却による帯域浪費と `sourceText: null` の意味混同を防ぐ実用的な改善（ただし `body` enum の非互換固定だけは緩めるべき）。 |
| `path=<path>` クエリ (`f2675c4:260`) | **必要（妥当）** | 元の文書の「要求 path が無い `missing` document」を成立させるため不可欠（ただし `spec/ux/` 外の読取禁止を追加必須）。 |
| 診断 code 一覧（13 種）と `severity` (`error / warning`) (`f2675c4:136-154`) | **必要（妥当）** | 元の文書で名前無しだった異常を独立実装で揃えるために必須。 |
| `UX_UNAUTHENTICATED` (401) (`f2675c4:335`) | **必要（妥当）** | 認証失敗と認可失敗の分離・`FORMAT_AUTH.md` の 401 リフレッシュ整合に必須。 |
| 短縮 commit ID の 422 拒否 (`f2675c4:38-39, 48`) | **妥当** | `revision` 一意性確保のため合理的（ただし JSON 例の `"abc123"` も完全 SHA 例に統一すべき）。 |

### 不一致

第 1 段階で自分が独立に問題としなかった（または判断を異にした）箇所のうち、先行修正が変更したものへの評価は次のとおり。

1. **`path` の Unicode NFC / NFD を畳まず UTF-8 bytes 完全一致とする規定 (`f2675c4:33-35`)**
   - **評価: 妥当**。第 1 段階では大文字小文字・`./`・symlink を挙げたが NFC/NFD の明示には至っていなかった。macOS/Windows/Linux 間のファイル名正規化差異で別文書を誤参照する事故を防げる良修正である。
2. **`revision` のみ指定（`branch` 省略）を「既定 branch から到達可能な commit」と定義 (`f2675c4:45`)**
   - **評価: 再検討が望ましい**。feature branch の commit SHA を `revision` のみで指定した呼び出し元が暗黙に既定 branch 基準で 404 になるのは驚きが大きい。branch と revision を組で扱う契約なら、`revision` 指定時は `branch` を必須（省略時は 422）とする方が意図せぬ 404 を防げる。
3. **`ux.bodyMarkdown` が frontmatter 除去後の派生であり hash 対象外であることの明記 (`f2675c4:267`)**
   - **評価: 妥当**。第 1 段階では本文二重返却の帯域問題に注力していたが、hash 対象を `sourceText` の生 bytes のみと再確認するこの補足は実装ミス防止に有効である。
4. **`repository_resolution_conflict` を「1 つに決まれば 200 top-level、決まらなければ 409」と二分割 (`f2675c4:152, 156-157`)**
   - **評価: 方向は妥当だが条件記述が不足**。第 1 段階の矛盾指摘に対する着眼点は良いが、「競合しているのに 1 つに決まる」具体条件（正規 ID 一致＋別名 alias 重複など）が書かれておらず、依然として実装者間で 200/409 の判定が割れる余地が残る。
5. **要求 payload の未知 field 一律 422 拒否 (`f2675c4:288-289`)**
   - **評価: 過剰寄り・要見直し**。クエリパラメータのタイプミス防止（例: `brnch` の無視防止）としては有用だが、JSON 要求ボディへの一律適用は後方互換デプロイを阻害するため、クエリと JSON ボディで方針を分けるべきである。

---

## 結論

**このまま An / Pf の実装に進めてはならない（着手を止めるべき）。**

先行修正（PR #5・#6）により `ux-reference-read-contract.md` の品質は大きく向上したが、(1) 実際に接続するための **エンドポイント・Pf 応答スキーマ・認証ヘッダ名・Tool scope 名が依然として未確定（後続 task 任せ）** であり、(2) **`?path=` の `spec/ux/` 外読取・cross-repo 依存先の非公開漏洩・閲覧可能候補 1 件へのサイレント誤解決** といったセキュリティ／正確性の欠陥が残存／新規発生しており、(3) **`ux` 抽出規則・`ux_definition` 版検証・他文書との整合** も未整備のままだからである。

### 実装に進める前に直すべきものの一覧

#### 最優先（セキュリティ・仕様矛盾・接続不能の解消）

1. **`?path=<path>` の対象範囲を `spec/ux/` 配下に厳格制限する**（`spec/ux/` 外の任意ファイルが `invalid` + `sourceText` で読める脆弱性を塞ぐ）。
2. **cross-repository 参照の依存先認可と非開示規則を追加する**（権限の無い非公開 repo B の `path` / `documentId` / `contentHash` / `relatedPath` を `dependencyFingerprints[]`・`diagnostics[]` へ漏らさない）。
3. **閲覧可能候補 1 件へのサイレント誤解決を見直す**（非公開候補と名前競合した別 repo へ警告なしで解決しない仕組みにする）。
4. **接続に必須な未確定 wire 契約を本文で確定する**（An/Pf の規範エンドポイント URL、Pf 応答の明示 JSON スキーマ、利用者 token 伝播方式［`aud` 付き短命交換トークンまたは制約付き委任＋非対話処理の扱い］とヘッダ名・Tool scope 名、An registry 照会および承認 provider の最小契約）。
5. **新規導入された境界矛盾を解消する**:
   - `listing: cache` かつ `repository.revision: null` 時のページネーション破綻（v1 ではページネーション自体を任意／将来拡張へ簡素化することを推奨）
   - `listing: cache` + `path=<path>` 未ヒット時の `missing` vs `unavailable` 矛盾
   - 読取専用契約に存在しない「承認 scope 要求による 403」受け入れケースの整理
   - `repositoryResolution`（特に `forbidden`）と HTTP 404/409/403 エラー envelope の二重表現の一本化、および `readState: unavailable` の説明からの「権限」の整理
   - `uxReferences` の `broken_value_reference` の HTTP ステータス（422 か 200 か）の明示
6. **Pf resolver の `解決済み root` 照合と `local root` 非開示の自己矛盾を解消し、`canonical remote` 正規化規則を定める**。

#### 実装着手前に揃えるべき契約仕様

7. **`ux` オブジェクトの規範スキーマ・Markdown 価値テーブル抽出規則・`spec/ux/` 走査と `ux_definition: 1` 版検証を定める**（`values[]` 列写像、問題・制約・シナリオの扱い、`service`/`owner`、cross-repo 価値参照の Markdown 記法）。
8. **`contentHash` の算出元を Git commit blob に限定する**（Windows `autocrlf` 等による working tree 差異を防止）、あわせて JSON 例の `"abc123"` を完全 SHA 表記へ統一する。
9. **`approval` の未規定項目と非 `ready` 文書のフィールド規約を補完する**（`approval.scope` 値域、来歴 `branch`/`revision`、`missing`/`invalid`/`unavailable` 時の `authoredLifecycle`/`approval`/`valueIds`、複数承認 record 選定、`readState: stale` 時の `approval.state`、`readState` の優先順位）。
10. **他文書との整合を取る**:
    - `FORMAT_AUTH.md`: エラー envelope 形式（object vs string）整合、および安全性問題（OAuth URL クエリトークン・`localStorage`・共有 `JWT_SECRET`・`ServiceAuth` 平文 HTTP/リトライ欠落）の改修計画化
    - `core-domain-ux-consumers.md` / `ux-value-dialogue.md` / `FORMAT_UX.md` / `praeforma-save-format.md`: 6 識別子表記統一、`unapproved` 廃止、`winIds`・共通エラー envelope 反映、構造 JSON の読取・承認境界の明記
    - `FORMAT_SPEC.md` §5・§11: `interface/` 必須契約項目の追加（後続の他サービス契約での再発防止）
11. **過剰制約の緩和**: v1 の cursor ページネーション必須化、`uxReferences` のトップレベル固定、`listing`/`body` への値追加非互換化および JSON 要求ボディ未知フィールド一律 422 拒否を見直し、段階的デプロイと An/Pf 側の設計余地を確保する。
