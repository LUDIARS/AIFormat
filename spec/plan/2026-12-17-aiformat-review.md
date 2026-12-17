# AIFormat レビュー（2026-12-17）

対象: LUDIARS/AIFormat `main` `14a97b5`（共通規約を直接参照し、旧同期コマンドを廃止案内だけにする #19）、当時未マージだった PR #14・#15。なお PR #14 はレビュー当日の夜に main へマージ済み（`582a001`）。
方法: テキスト精読のみ。取得物が実行リスク検査に引っかかったため、ビルド・テスト・スクリプト実行は未実施（許可待ち）。Cernere / Lorica / Anatomia 等の他リポジトリ現物は未確認。

## 総評

方向性は強い。「正本は1つ、各プロジェクトは直接参照」「認証前に params を解釈しない」「未知 code を成功側に倒さない」「存在の非開示」「所見に秘密値を載せない」は正しい。

問題は3つに集約される。

1. **方針転換に本文が追随していない** — 直接参照化（#19）・認証書き直し（#12）・transport 移行（#10/#13）の後も、旧 sync/配布・旧認証・GitHub PR/CI 前提の記述が規約本文と `.claude/` に残り、一部は現行ルールと正面衝突する。
2. **protocol は実装着手可能な契約になっていない** — 資格情報の種類・束縛・検証鍵・失効 wire・数値上限が未確定のまま、UX 読取契約側だけ Tool JWT 前提で具体化されている。
3. **漏洩対策の道具自体に「検出なし」と誤判定する経路がある** — leak scanner の非 strict 既定と除外、repository-reset のスクラブ不完全＋公開前再走査なし。

## Critical

### C-1. repository-reset の履歴スクラブが不完全で、公開前検証もない
- `scripts/repository-reset/history-rewriter.mjs:45-55`: NUL を含む blob は素通し。バイナリ／UTF-16 内の登録語が公開履歴に残る。非 UTF-8 テキストは `toString("utf8")` 経由で置換され、Shift_JIS 等が U+FFFD に化ける。
- commit header は tree/parent 以外素通し（author/committer 名・メール、`gpgsig-sha256` 等）。annotated tag・notes・gitlink 先は対象外で、bundle は cleaned ブランチのみのためタグ等は失われる。
- 置換は文字列形式 `replace(pattern, replacement)`。keyword id に `$&` 等が入るとマッチした秘密値が再挿入され得る（C++ 側は回避済み、JS 側未対応。id の検証範囲は未確認）。
- 書き換え後履歴への再スキャン（blob・パス・header・バイナリ）がなく、検証はコミット数一致のみ。そのまま clean ブランチへ push され得る。
- 修正: 置換を関数形式に。バイナリ／UTF-16／非 UTF-8 は検出したら失敗させるか明示変換。header 全体・tag を対象化。push 前に全オブジェクト再走査で残存ゼロをゲート化。history-rewriter 単体テストを追加（現状なし）。

### C-2. `serviceAuth` の正体が契約間で食い違い、弱い方が具体化されている
- `protocol/service-transport.md`「未確定」: Tool JWT か service token か未決定。Tool JWT は `aud` が無く発行 API も無いと自認。
- `protocol/ux-reference-read-contract.md`「サービス間の認証と認可」: それでも `serviceAuth` = Tool JWT、`scopes` 検証と固定し、error 判定順にも組み込み済み。
- `FORMAT_AUTH.md` §1–§1.1 には宛先限定 service token（PASETO、`aud`+`scope`、15分）が既にある。
- 修正: UX 契約を「資格情報の種類は transport の未確定に従う」と抽象化。`aud` 必須の service token に一本化し、Tool JWT のサービス間利用を明示禁止。未確定が解けるまで実装着手を止めるゲート文を `protocol/README.md` に置く。

### C-3. TLS 相手・`serviceAuth`・`subjectAuth` の束縛が無い
mTLS は接続相手だけを示し、資格情報の接続束縛は未確定。`serviceAuth` 主体と TLS 相手の一致、`subjectAuth` 発行元と `serviceAuth` 主体の一致が要求されていない。宛先限定の無い Tool JWT と組み合わさると、転送された token の再提示が現実的になる。
修正: 主体一致を必須化、`jti`＋replay cache、時計ずれ許容（例 ±30秒）を明記。

### C-4. HS256 JWT の検証鍵配布が未定義
`FORMAT_AUTH.md` §1 の project token／Tool JWT は HS256 だが、受け手がどう検証するか・鍵を誰が持つかが無い。全 service が同じ秘密を持つなら任意主体の token を偽造可能。Cernere 照会方式なら障害時挙動（fail-closed か）が必要。
修正: token 種別ごとに署名方式・検証鍵入手・`kid`・ローテーション・失効確認・障害時挙動を表で固定。

### C-5. Cernere 常時セッション失効に wire・世代・原子性が無い
「切断で全利用者セッション失効、再接続後も復活させない」はあるが、wire・伝播方式・`ping` 間隔が未確定。証明にセッション世代（epoch）が無いと「切断前発行」を判定できず、受け入れケース自体が実装不能。確認と利用の間の TOCTOU、処理中要求の扱いも未定義。
修正: epoch を証明とセッションに刻み、無応答判定時間を数値で定めて「即時」の意味をその上限として定義。計画的再起動でも全失効する運用影響を決定として明記。

## High

### H-1. `.claude/` が現行ルールと正面衝突
- `.claude/commands/integration_test.md:8-10`: 「fix ブランチ → push → PR発行」「CI完了を待機」。参照先 `.claude/agents/integration-test.md` は存在しない。対象は Ars 固定（Rust backend）で共通規約リポジトリの内容ではない。
- `.claude/skills/` は規約本文の複製で既に陳腐化（db-migration ≒ RULE §2、npm-scripts ≒ RULE_TECH_STACK、spa-architecture は旧 WS module_request 方式）。
- 一方 `RULE.md` §6.5 は main 以外 push・GitHub PR・GitHub CI 禁止、`README.md:60-62` はスキル・コマンド同期廃止を明言。
- 修正: integration_test 系は削除（Ars 側へ移管）。残すスキルは「いつ使うか＋正本のどの節を読むか」だけに削る。

### H-2. 認証の正本が二重化し、`RULE.md` §1 が旧方式のまま
`RULE.md` §1.2 は `GET /ws?token=<jwt>` と token を URL query に載せる例示で、`FORMAT_AUTH.md` §2.3「access token を URL に載せない」と正面衝突。ping/pong に nonce・認証が無く、`module_request` に要求 ID・冪等性・error code 体系が無い。§5 は個人データ保管禁止を掲げつつ Profile API 結果（role 含む）の Redis 1時間キャッシュを指示し、権限剥奪の反映遅延に直結する。
修正: `RULE.md` §1 は原則だけに削り、手順は `FORMAT_AUTH.md` と Cernere spec への参照に置換。role は短 TTL か都度確認に。

### H-3. 「PR」の指すものが未定義で、運用と両立していない
禁止側は `RULE.md:369`「GitHub PR は禁止。PR は Revisor 経由」「GitHub はリリースバージョン管理のみ」。使用側は HARNESS・RULE_CODE・REVIEW 等の無印「PR」、RULE_CODE §20／RULE_SRE §3 の GitHub Issue 化。実際 #5〜#19 と未マージ #14・#15 は GitHub branch/PR で出ている。
修正: 「本書の PR は Revisor PR」と定義して全箇所置換、Issue は使う／Actio 一本化を決定、例外運用があるなら条件を明記。

### H-4. CI 廃止後の機械担保が「レビューで確かめる」に後退
`spec/setup/local-verification.md:59-63`: spec 構造・個人データ列・マイグレーション・latest.json 検査スクリプトを 2026-12-16 に廃止し「レビューで確かめる」。C++ テストは Revisor 未登録、Windows 未ビルド。HARNESS 自身の原則「強制できるものは記憶に頼らない」と逆行する。
修正: GitHub CI に戻す必要はない。廃止検査を Revisor 登録テスト／ローカルゲートとして再登録し、提出前必須検査と実行主体を表で明記。未登録は「未担保」と所有者・期限付きで明示。

### H-5. 廃止スタブが「成功」を返し続け、移行完了の判定手段が無い
`sync.sh`／`sync-local.sh` は案内を出して正常終了（`spec/setup/rule-distribution.md` 自身が「終了コードでは適用を確認できない」と認める）。`.github/workflows/harness-checks.yml` は何も検査しない job が green を返し、`aiformat_token` secret も受け取り続ける。呼び出し元一覧・期限・確認方法が無い。
修正: 移行台帳（対象リポジトリと確認日）を文書化し、スタブに撤去条件と期限を切る。

### H-6. フレーム・資源上限が数値として存在しない
`service-transport.md`: `length` 上限・`ping` 間隔未確定、CBOR 深さ・要素数は Lorica へ委譲（未確認）。UX 読取は既定で `spec/ux/` 全文書返却、pagination 無し、上限未確定。巨大フレーム確保、slowloris、in-flight 無制限、応答が上限を超えた場合の分割不能が実装者任せ。
修正: length／資格情報／CBOR／in-flight／受信タイムアウト／応答サイズと超過時 error を数値で定める。

### H-7. leak scanner が「検出なし」と誤判定する経路が多い
- `tools/src/leak/scanner.cpp:115-138`: 読めない／大きすぎるファイルは非 strict 時に黙って飛ばし、NUL 含み（UTF-16 含む）は常に対象外。`leak-scan` は `strict=false` なので、読めないファイルに秘密があっても exit 0 になり得る。
- 除外により追跡済みでも `.env*`・バイナリ拡張子・lockfile・`build/dist/node_modules` は走査されない。`.env` がコミットされていてもゲートは通る。
- キーワード空だと組込み検出器（private-ip / local-path）も走らず clean を返す。
- 修正: ゲート用途は strict 既定、「飛ばした数・理由」をレポートと終了コードに反映。`.env*` 等は存在自体を所見に。キーワード空でも検出器を走らせる。

### H-8. 信頼できない checkout 内で git/gh を起動する経路
Windows `process_win.cpp` は `lpApplicationName=nullptr`＋作業ディレクトリ＝対象リポジトリで `CreateProcessW` するため、リポジトリ直下の `git.exe` が PATH より先に拾われ得る。git 自体も `.git/config` を読むため `core.fsmonitor`、textconv（`cpp/rules/lib/git-diff.mjs` の `git diff` に `--no-textconv` がない）、`url.insteadOf` 経由の `ext::` 転送で任意コマンド実行になり得る。環境変数も丸ごと継承。
修正: 実行ファイルは絶対パス解決、環境最小化、git に無効化オプションと転送プロトコル allowlist。

### H-9. パス境界の検証不足（トラバーサル／symlink）
`scanner.cpp:141-151` の `tracked_targets` は相対パス未検証で `root / path` を作るため `../`・絶対パスで root 外を読む。`read_text_file` は `symlink_status` 確認後に symlink 追従で読むため TOCTOU。`git-diff.mjs` は変更ファイルを無条件 `readFileSync`（symlink 先読み、FIFO ブロック、timeout なし）。
修正: 正規化後に root 配下を検証、`O_NOFOLLOW` 相当＋通常ファイル確認を開いた FD に対して行う。

### H-10. atomic_write が秘密ファイルの権限を緩める
`tools/src/common/atomic_write_file.cpp:96-98`: 一時ファイルを 0644（umask 依存）で作って rename するため、0600 のキーワード設定が `leak-scan add/remove` 保存で world-readable になり得る。一時名は予測可能（`path.tmp-<pid>-<attempt>`）。直接テストも無い。
修正: 既存 mode を作成時に引き継ぎ、新規秘密ファイルは 0600 既定、一時名乱数化、テスト追加。

### H-11. cpp/rules のゲートは PR 自身で弱められる
対象リポジトリ内の `cpp-rules.json` で大半の規則を `disable` でき、除外も広げられる。`vendor/`・`external/`・`third_party/` は常時除外。未閉鎖 `NOLINTBEGIN` はファイル末尾まで抑制。検査は追加行のみで、移動・リネーム・typechange は素通り。
修正: 設定変更自体をレビュー必須／ベース側設定で判定、未閉鎖 NOLINTBEGIN はエラー。

### H-12. repository-reset の移行が非原子的で TOCTOU がある
`github-lifecycle.mjs`: rename → create → finalize の途中失敗で元リポジトリが改名済みのまま残り、ロールバックも中間状態保存もない。`original.description` を無スクラブでコピー。finalize は ID 確認後に名前で操作するため同名差し替えに弱く、archive は最後に private 化されるので公開窓がある。push は create-only でない。
修正: 段階状態を永続化して再開可能に、失敗時は可視性を先に private へ、push は `--force-with-lease` 空期待で create-only を原子的に保証。

### H-13. 書き込み系（対話 session）の冪等性が無い
`protocol/ux-value-dialogue.md`: session 作成・回答に冪等キーが無く、再送で二重作成、回答再送は版競合となり適用済みか区別できない。transport 側は「書き込み契約は各自定める」と警告しているが対話契約が定めていない。operation 番号も未割当で HTTP 例示と二重定義。
修正: client 生成の冪等キー（保持期間付き）を必須化し、同一キー再送には元の結果を返す。

### H-14. cache 応答時の認可再確認が未定義
UX 読取は provider 停止時に cache の stale 本文を成功応答で返すが、subject 単位の区別や返却時点の閲覧権限再確認が無い。権限を失った subject に返せば存在非開示が崩れる。
修正: cache 返却時も現在の閲覧権限を再確認し、確認できなければ本文を返さない。

### H-15. CBOR 規則の検出手段が未確定
重複 key・禁止型・最短形・definite length を要求するが、nlohmann_json 通常読込は重複 key を後勝ちで通すと自認し、検出方式は未決定。整数範囲、不正 UTF-8、応答側検証も未定義。
修正: SAX 等の検証パスを必須化し、違反ケースのテストベクタを契約に添付。

## Medium（抜粋）

- 直接参照に版固定が無く、規約変更が全プロジェクトへ即時波及する。破壊的変更の告知・猶予・互換性が未定義（`spec/interface/rule-distribution.md` と貼り付けテンプレートの `blob/main` 無固定リンク）。
- レビュー様式に CI 前提項目が残存（`common/REVIEW_VULNERABILITY.md` §2、`REVIEW_QUALITY.md` の CI green 項目）。CI を置かない方針なら死に項目か誤誘導になる。ローカルゲート／Revisor 審査に読み替えを。
- 陳腐化: `RULE_DATA_SCHEMA.md` の Drizzle ORM（RULE_TECH_STACK は ORM 不使用）、整備先 `spec/data-schema.md`（標準は `spec/data/`）、`skills/github-history-migration/SKILL.md` の個人絶対パス `E:/Document/Ars`、`FORMAT_CC_HARNESS.md` の 2026-09-10 時点「未確認」のまま。
- HARNESS が参照するスキル・メモリ（full-set-implementation 等）がリポジトリ内に無く、直接参照で解決できない。
- AIFormat 自身の spec が標準分類から外れる: `faq/`・`knowledge/` 無し、問題記録は `spec/plan/problem_logs/`（標準は `knowledge/problems/`）、`spec/tasks/` 8件に状態判定なし、ドメイン定義の `presetRules`／`templateRules` は全て空で規約強制未使用。
- 導入コストが高く最小プロファイルが無い。リポジトリ種別×必須／推奨／対象外の適用マトリクスと「まずこれだけ」セットが欲しい。
- 認証前の情報開示: transport の判定順では未知 operation 判定が認証前に読め、operation 存在探査を許す。判定順表を一本化し、認証前に返してよいのはフレーミング異常のみと明記。
- `retryable` の二重管理（台帳とフレーム flags）と再送ポリシー不在（backoff・上限・期限なし）。認証失敗時の指数バックオフは資格不正と一時的障害を区別していない。
- 承認（approval）の意味論未完成: fingerprint 計算方法、record 順序付け、path を identity に含めるか、が未定義で `stale` 判定が実装ごとに割れる。
- 上限・DoS: `read_file` 既定 2GiB-1、所見数・キーワード数無制限、`parse_json` 深さ制限なし、cpp/rules のファイル単体上限なし。
- エラー文言への漏洩: `github_repositories.cpp` は git/gh stderr を無制限に失敗文言へ。端末出力の無加工ファイル名等で ANSI エスケープ注入が可能。
- POSIX process は直接の子だけ kill するため孫プロセスが timeout 後も残る（Windows は Job Object で全体停止、非対称）。
- `list_organization_repositories` は `--limit 1000` 固定で、1000件超の組織では派生キーワードが黙って欠ける。
- utf8bom は変換失敗があっても exit 0、未知フラグ黙殺、UTF-8 妥当性を見ず BOM 付与。repo-status は git 失敗を空出力として clean 表示し exit 0。
- ハッシュラベルは無塩 SHA-256 先頭12桁（48bit）で推測可能な名前は辞書攻撃で照合可能。

## 良い点

- 移行手順の慎重さ（一括削除しない、固有追記を退避、読めなければ止める）、sync スタブが対象に触れない安全側設計、workflow スタブの `permissions: {}`。
- レビュー評価の機械化（重大度→A〜D 導出、未確認キャップ、安定 ID、対象外の扱い）。
- `planned`／未実装の明示、現物との差分表、未整備を隠さない開示。
- 認証前に params を解釈しない、未知 code／状態を成功側に倒さない fail-closed、存在非開示の一貫性。
- shell を介さない子プロセス起動、timeout・出力上限の境界層集約、所見に秘密値を載せない設計。
- ドメイン定義10件が所有／非所有範囲を明記している。

## PR #14・#15 について

どちらも base が `ded90da`（#13）で、その後に #16（識別子台帳）・#17（トレース）・#18（状態とエラー）・#19（直接参照化）が main に入っている。

- **PR #14**（再レビュー指摘6箇所の差し戻し）: 未知 code の retryable 扱い、contractVersion 判定順、error envelope の経路別明記など、本レビューの指摘の一部に直接効く。レビュー当日の夜に main へマージ済み（`582a001`）。#16〜#18 と同じ protocol／FORMAT_AUTH を触る変更だったため、意味衝突が残っていないかはマージ後の再確認が望ましい。
- **PR #15**（仕様棚卸し）: Drizzle 記述、個人パス、problem_logs 移動、repo-status／utf8bom の feature spec 追加など、本レビューの Medium 指摘の多くを既に直している。#19 と README／spec 周辺が重なるため、こちらも rebase 前提。PR 本文の「残したもの」10件は本レビューとほぼ一致しており、棚卸しの質は高い。

PR #15 は「そのままマージ」ではなく「rebase → 差分再確認 → マージ」が妥当。

## 推奨する着手順

1. `.claude/` の矛盾指示の削除・参照化（H-1）— エージェントが即座に誤動作する
2. `RULE.md` §1 の旧認証手順の削除（H-2）— セキュリティ境界の誤実装に直結
3. PR #15 を現 main へ rebase して取り込む（既に直っている指摘を二重に直さない。PR #14 はマージ済み）
4. `serviceAuth` の一本化と実装着手ゲート（C-2〜C-5）— protocol 実装を始める前に必須
5. repository-reset の公開前再走査ゲート（C-1）と leak scanner の strict 既定化（H-7）
6. 「PR／Issue」用語と運用の確定（H-3）、廃止検査のローカルゲート再登録（H-4）、スタブ撤去条件（H-5）

## 未確認

- ビルド・テスト実行（許可待ちのため未実施）。PR #15 本文では tools 386件・Node 154件 green と報告されているが、現 main での再現は未確認。
- Cernere／Lorica／Anatomia／Praeforma の現物との整合。
- Windows ビルド（README でも未実施と明記）、asan-ubsan preset、LLVM 19。
