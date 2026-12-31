# HARNESS — 作業開始時に読む入口

LUDIARS のリポジトリで**作業を始める前に最初に読む**文書。
「設計を毎日レビューして直す」のではなく、**書く前にハーネス(枠組み)を揃える**
ことで、設定・コード配置・進め方の判断をその場で正しく着地させる。

> このページは AIFormat 全体への入口かつ要約。各項は詳細ルールの
> **正本へのリンク**を持つ。迷ったらリンク先を読む。リンク先と本ページが
> 食い違う場合は **リンク先(正本)が優先**。

---

## ハーネスの原則 — 強制できるものは記憶に頼らない

Ccによるプロジェクト別DDD・テスト受入条件、フック観測、LLM不要のオンタイムテストは
[`FORMAT_CC_HARNESS.md`](./FORMAT_CC_HARNESS.md) を参照する。設定と実際の適用・検証結果は分けて扱う。

ハーネスの目的は、正しい行動を**既定の最短経路**にし、逸脱を構造的に起きにくく
することにある。要は「AI が覚えて守る」ことではなく、**強制できるルールは
仕組み側へ落とす**こと。各ルールは次のどれで担保するかを意識する:

- **記憶** — このページ / メモリ / スキルを参照して守る。柔軟だが**陳腐化に弱い**。
- **フック強制** — 着手前後に harness フックが自動で文脈注入・検査する
  (例: Anatomia `supply→verify` が着手前の着地点・適用ルールを自動供給)。記憶より強い。
- **ローカル検証ゲート** — リリース前に機械が落とす(型 / lint / テスト /
  スキーマ突合)。**最も強い**。

**フック・ローカル検証で担保できるものは記憶に頼らない。** 文書が古くなっても
仕組みが残る。新しいルールを足すときは「これは記憶 / フック / ローカル検証の
どれで守るか」をまず決める。

---

## 0. 使い方

- **作業開始時にこのページを確認する**(セッションごとに 1 回。内容はキャッシュ可)。
- 着手する作業を下記 3 軸で点検してから手を動かす:
  1. **設定をどうするか** → §1
  2. **コードをどう配置するか** → §2
  3. **作業をどう進めるか** → §3
- 個別の深い判断(認証フロー・DB マイグレーション・テスト設計など)は
  §1〜§3 から各 `RULE_*.md` / `FORMAT_*.md` に降りる。
- **ループを閉じる**: 作業終了時は `/mmtask` のタスクを消費し、`session-end` で
  残作業報告・memory 更新まで行う。**開始(読む)と終了(残す)を対にする** —
  どちらか片方だけだとハーネスが回らない。

---

## 1. 設定をどうするか

環境統合(サービス間連携・常駐ツール・dev 起動・自動化エージェント)の
設定とシークレットの扱い。**正本: [`RULE.md`](./RULE.md) §7 /
[`FORMAT_AUTH.md`](./FORMAT_AUTH.md)。**

- **統合設定はファイルで一元管理する。** 接続先 URL / port / 機能フラグ /
  cwd / ログ root / ポーリング間隔などの「環境変数相当」は、起動のたびに env を
  手で渡す運用に依存させず、**リポジトリ管理下の設定ファイルで宣言**する。
  非シークレットの統合設定はコミットしてよい。単一 loader で読み、env override は
  許容するが **既定値はファイル**。「手元だけ env を立てれば動く」状態を残さない。
- **シークレットは平文保存しない。** API キー / トークン / `client_secret` /
  パスワードは平文でファイル・DB・ログ・設定に置かない。検証だけなら salt 付き
  ハッシュ、復号が要るなら AEAD 暗号化(鍵は本体と分離)。設定ファイルには
  **参照名のみ**を置き、実体は Excubitor Vault に登録してサービス起動時の env 注入で渡す
  (正本: Excubitor `spec/feature/vault.md`)。
- **認証・セッションは Cernere に集約する。** JWT / OAuth refresh token 等の
  責務は各サービスに持たせない([`RULE.md`](./RULE.md) §1 / §5)。
- **設定の保存先**: Claude 設定(settings.json / hooks / skills / state)は
  各ワークスペース配下の `.claude/` に置く(ユーザフォルダ `~/.claude` は
  global preference のみ)。

新しい環境変数を増やしたら設定ファイル(と `.env.example` 相当のテンプレ)に
**必ず反映**する。

---

## 2. コードをどう配置するか

「どこに・どの粒度で・どの依存方向で」コードとドキュメントを置くか。
**正本: [`RULE.md`](./RULE.md) §4 / [`RULE_CODE.md`](./RULE_CODE.md) /
[`RULE_CODE_CPP.md`](./cpp/RULE_CODE_CPP.md) (C++ リポ) /
[`RULE_DATA_SCHEMA.md`](./RULE_DATA_SCHEMA.md) /
[`FORMAT_SPEC.md`](./FORMAT_SPEC.md)。**

### 2.0 着手時バンドル — ドメイン定義 → 再利用探索 → テスト計画 → 実装 → 検証 → 回帰

コードを書く前後の手順は **1 本のパイプライン**として固定する。
4 つの規約(ドメイン先行 / 再利用探索 / テスト対計画 / 回帰)を個別に覚えるのではなく、
**この順で 1 束**として着手時に揃える。正本: [`RULE_CODE.md`](./RULE_CODE.md) I-0 / §6 /
[`RULE_TEST.md`](./RULE_TEST.md) §2 / §4。

| 手 | 何をするか | コマンド | 担保要件 |
|---|---|---|---|
| 1 | **ドメインを定義する**(未定義なら書かない) | `anatomia.mjs where --project <name> --task "..."` → 未宣言なら `spec/domains/` を先に書く | フック(supply)+ Revisor gate を強制にする |
| 2 | **再利用できる実装を解析グラフから探す** | `anatomia.mjs find` / `context` / `callers` | フック(supply)へ候補を注入 + PR 説明への採否記載(レビュー観点) |
| 3 | **テストを対で計画する**(Augur が Anatomia を見て設計) | Anatomia の `test-suggestions` を入力に `augur plan` | フック(supply)へ計画を注入 + Revisor 登録テスト |
| 4 | 実装(src と tests を同じ変更単位で) | — | — |
| 5 | **検証** | `git diff \| anatomia.mjs verify --repo <path> --json`(exit 0 が pass) | フック(verify)を block にする + Revisor gate |
| 6 | **回帰**(変更種別に応じた既存テストを回す) | 各リポの登録テスト(`kinds` による選別) | ローカル検証ゲート(Revisor) |

- **1: ドメインを定義する前にコードを書かない。** ドメインは設計時点で決まる。
  `where` の結果が既存ドメインの守備範囲なら `membership` に `pathPattern` を
  1 行足す(src と tests を対で)、守備範囲外なら **先に**
  `spec/domains/<name>.domain.json` を書き、同じ PR に含める。
  適用範囲は**今回触る範囲のドメイン**(リポ全域の台帳整備を着手条件にはしない。
  全域の未分類は `anatomia domains program` で別途診断する)。
- **2: 探した結果と採否を残す。** 見つけた候補を使うか否かは §6 の DRY 判断
  (責任が同じものだけ括る)で決め、**採否と理由を PR 説明に 1 行**書く。
  「見つけたら必ず使う」ではない — 早すぎる抽象化は §6 で禁止。
- **3: テスト計画は実装前に立てる。** Augur は Anatomia の `test-suggestions`
  (変更範囲・entry point・既存テスト等)を入力に計画を返す。計画に無いテストを
  勝手に減らさない。
- **1・5 は記憶ではなくフック強制**(harness の Anatomia `supply→verify`)で担保する。
  supply / verify / Revisor gate が advisory のまま、または解析不能を通す状態では
  強制済みとみなさない(→ 「ハーネスの原則」)。委託で書かせるときもこの 6 手を指示に含める
  (Codex には hook が効かないため seed に明記)。
- **未宣言を残すと、穴を開けた本人ではなく後からそこを触った PR が止まる**
  (`target domain is still missing`)。ドメイン JSON はパースできないと
  警告なく捨てられ「宣言し忘れ」と区別がつかない。書いたら JSON parse と
  正規表現を必ず通す(JSON なので `\.` と二重エスケープ)。
- 正本ディレクトリは `spec/domains/`。これがあれば `.anatomia/domains/` /
  `spec/data/ontology/` は読まれない(→ §2.4 / [`FORMAT_SPEC.md`](./FORMAT_SPEC.md))。
- **設計レビューはドメインから入る** →
  [`common/REVIEW_DESIGN.md`](./common/REVIEW_DESIGN.md) §0。
- **コアドメインの UX を先に読む。** `spec/ux/product.md` と `spec/ux/<domain>.md`
  ([`FORMAT_UX.md`](./FORMAT_UX.md)) の問題・価値・制約を起点に、ドメインと検証を計画する。
  Anatomia と Praeforma は同じ正本を参照する。書式導入だけを自動強制済みと扱わない。

### 2.1 単一責任 + ファイル分割(必須)

- **1 クラス / 1 モジュール / 1 関数 = 1 責任**([`RULE_CODE.md`](./RULE_CODE.md)
  §1)。「○○ かつ △△ をする」は分割の候補。`Manager` / `Util` / `Helper` に
  雑多を詰め込まない(God Class 禁止)。
- **1 ファイル 1 責務**([`RULE_CODE.md`](./RULE_CODE.md) §2)。分割の判断軸は
  **責任であって行数ではない**。見直しの目安は 1,000 行、絶対上限は 3,000 行 (3,000 行以上は置かない)。無関係 2 責務なら
  100 行でも割る。**着手前に `/coding-conventions` スキルを参照。**

### 2.2 コア / モジュール分離

- **コアは最小実装のみ**(認証・セッション・基本データモデル)。便利機能を
  コアに混ぜない。**拡張はモジュール化し着脱可能に**する。コアはモジュールに
  依存しない([`RULE.md`](./RULE.md) §4.1)。

### 2.3 データの置き場所

- **個人データは各サービス DB に持たない。Cernere が単一情報源**
  ([`RULE.md`](./RULE.md) §5)。氏名 / email / role / トークン等は `id` を
  FK アンカーとしてのみ保持し、Profile API で取得する。
- DB / 永続データの種別分類・保存先・保護区分は
  [`RULE_DATA_SCHEMA.md`](./RULE_DATA_SCHEMA.md) に従いリポ直下の `cernere.data.yaml` で宣言し、
  `spec/data/data-schema.md` はそこから生成する。
- マイグレーションは番号連番 + 冪等(`IF NOT EXISTS`)、`DROP TABLE` /
  `DROP COLUMN` / 型変更は禁止([`RULE.md`](./RULE.md) §2)。

### 2.4 ドキュメントの置き場所(spec/)

- 設計仕様はルート `spec/` の標準 9 分類
  (`data` / `domains` / `faq` / `feature` / `interface` / `knowledge` / `plan` / `setup` / `test`)を
  基本とする([`FORMAT_SPEC.md`](./FORMAT_SPEC.md))。分類は固定せず、`tasks/` など
  プロジェクト固有の正本を表すフォルダや直下ファイルを許可する。`plan/`・`faq/`・
  `knowledge/`・`domains/` 以外の 5 分類が無い場合はレビューで指摘する。
- **発生した問題・障害の記録は `spec/knowledge/problems/` に蓄積する**
  (1 問題 1 ファイル。症状・原因・解決策・再発防止 —
  [`FORMAT_SPEC.md`](./FORMAT_SPEC.md) §8)。小規模な正本や索引は `knowledge/` 直下でもよい。
- 実装に入る前に、第 I 部の 4 点(ドメイン・採用アーキ・目的と重視点・設計判断)を
  `spec/` に宣言してから書く([`RULE_CODE.md`](./RULE_CODE.md) 第 I 部)。

### 2.5 技術スタック

- Web サービスのサーバーサイドは **C++**、フロントエンドは **TypeScript**、ネイティブ機能を持つデスクトップは
  **Rust + Tauri**。既定どおりなら「既定に従う」で良く、外す場合は理由を
  `spec/` に書く([`RULE.md`](./RULE.md) §4.2 / [`RULE_TECH_STACK.md`](./RULE_TECH_STACK.md))。

---

## 3. 作業をどう進めるか

「どの順序・どの粒度・どこまで自走で」作るか。デイリーレビューに頼らず、
**進め方そのものをハーネスとして固定する**。

### 3.0 ゴールを起点に着手する(セッション開始)

- **起動時に作業対象(リポ / ブランチ / 開発コード)を選ばせない。** 各セッションは
  「ゴール」を持つ(既定=**完成まで実装**、`/co-goal` で変更。Concordia が起動時に
  ゴール起点の指示を注入する)。「起動時に選ばれないと以後設定されない」欠陥を避ける。
- **スコープ(対象リポ / ブランチ / 作業範囲)は起動時に固定せず、最初の指示で確定**
  する。最初の指示でスコープが判断できない場合**のみ、1 度だけ**自由文で確認する
  (AskUserQuestion ピッカーは使わない)。明確なら即着手する。
- **ゴールが自走の強さを規定する。** `complete`(完成まで自走)/ `scoped`(範囲限定で
  自走、範囲超過は確認)/ `watch`(様子見=自走せず各ステップ確認)。→ §3.2。

### 3.1 フルセットで作る(No-MVP)

- AI が実装する機能は **MVP / 最小縦切りを作らない**。設計済みの機能を
  **フルセットで実装 → 配線 → テスト**まで通す。タスク分解は全機能を
  feature 単位・SRP で列挙する(「まず最小から」と縮めない)。
  → スキル `full-set-implementation`。
- 「あと一押しで直りそう」で同一実装を直し続けない。**同一目的・同一
  アプローチで 3 回失敗したら実装を捨てて方式から作り直す**(3 アウト制)。
  → スキル `three-out-rule`。

### 3.2 一気通貫で自走する

- **承認ゲート無しで 調査 → 設計 → 実装 まで一気通貫**で進め、設計書
  (`spec/plan/`)を残して事後報告する。フェーズ分割で逐次承認を取らない。
  → スキル `prototyping-flow` / メモリ `autonomous-impl-flow`。
- **例外: 破壊的・外向きの操作は事前確認する**(削除 / 上書き / 公開 /
  外部送信)。この自走ルールは破壊的操作の事前確認を免除しない。
- **指示の範囲だけ作る。** 依頼物の種類・形式・範囲だけを作り、便利
  スクリプトや「ついで」を勝手に足さない。規約に反する指示は着手前に指摘する。

### 3.3 ローカル開発 → main へリリース

- **GitHub の `main` 更新は GitHub App 経由のみ。`main` への直 push は禁止。**
- **`main` 以外のブランチも push 禁止。** feat / fix / その他の開発ブランチは
  ローカルだけで管理する。
- **編集は worktree 経由**で行う(メインチェックアウトでブランチを切り替えない。
  並行セッション・自動化が同一 working tree を壊すため)。worktree は
  最新の**ローカル `main`** を base に切る(統合先はローカル main。
  `origin/main` はリリース済みの版であり、未公開のローカル統合分を含まない)。
  → [`RULE.md`](./RULE.md) §6 / スキル `worktree-hygiene`。
- **AI 実装は 1 PR 集約**(フェーズ分割しない)。
- **解析成果の固有情報はコミット禁止。** Omnipotens 等の解析パイプラインが
  生成するタイトル/案件固有の成果物(仕様・戦略・数値・結論)は、対象プロジェクト
  オーナーの明示承認が無い限りコミット / push / PR しない(クローズド案件は厳禁。
  コミットメッセージ・PR 本文にも固有名・固有内容を書かない)。共有リポに
  入れてよいのはタイトル非依存・公開情報のみのキャッシュだけ。成果物は
  ローカル(`review/Omnipotens/<title>-local-only/` 等 Git 管理外)に留める。
  GitHub の PR は事後に完全削除できないため、予防が唯一の統制。
- **GitHub PR は禁止。PR は Revisor 経由で行う。** 開発・レビュー・統合は
  ローカルで完結させ、GitHub のブランチ / PR / CI を開発経路に使わない。
- lint / build / typecheck / test 等のローカル検証を終えた変更だけを local main
  に集約し、**GitHub App 経由でリリースバージョンを GitHub の `main` へ公開**する。
- GitHub へ公開する変更には、**プロジェクト正本のバージョン更新を必ず含める。**
- **メジャーと大きいマイナーのバージョンアップでタグを打つ。** メジャータグは
  人間判断、マイナータグは AI 判断とし、タグも GitHub App 経由で公開する。
- 詳細は [`RULE.md`](./RULE.md) §6.5 を正本とする。

### 3.4 検証は実経路で裏取りする

- 委譲(Sonnet 等)の「ビルド green / テスト green」報告を鵜呑みにしない。
  **フラグ隔離 / 条件コンパイルされた ON 経路、実 DB 書き込み経路、consumer の
  リンクは自分で実走して裏取り**する。fake-dep / 注入テストは実 SQL 経路を
  検証しない。詳細は [`RULE_TEST.md`](./RULE_TEST.md)。

### 3.5 選択肢の評価軸

- 優先順位・選択肢比較・設計判断は、日数 / 金額ではなく
  **(1) AI 学習量 (2) 作業コスト (3) 解決度 (4) 主目的との一致度** で評価する
  (人間が手を動かさない環境のため日数・金額はトレードオフにならない)。
  → スキル `decision-metrics`。

### 3.6 完了の定義 (Definition of Done)

自走(§3.2)の終点を次で固定する。**全部を満たすまで「完了」と報告しない:**

1. 設計済み機能を**フルセットで実装 + 配線**した(§3.1。MVP で止めない)。
2. **テストが green**(該当アーキのテスト種別 — [`RULE_TEST.md`](./RULE_TEST.md))。
   新機能のテストだけでなく**既存テストの回帰**も含む(§2.0 手 6 / RULE_TEST §4)。
3. **実経路で裏取り**した(§3.4。ビルド green の自己申告で代替しない)。
4. ローカル統合 → main リリース → クリーンアップまで通し、公開した場合は
   **origin 実体で確認**した(§3.3)。
5. 残タスク・学びを**記録**した(§0 のループ閉じ)。

### 3.7 トレースを残す(観測可能性)

- 新機能・不安定機能は初期に**過剰レベルでログを仕込み**、安定後のローカル変更で
  落とす(撤去条件はローカルのタスク管理に記録)。→ スキル `verbose-logging-bootstrap`。
- LLM コスト等の横断計装は集約ハブ(Anatomia)へ送る。「動いたか」だけでなく
  「いくらかかったか / どこで詰まったか」を残せる状態にしておく。
- **エラーは握りつぶさない(必ず出力 / 致命は fail-fast)。** `catch {}` /
  `.catch(() => {})` / 「best-effort」で例外を黙って飲むのは厳禁。**致命**(待受不可・
  続行不能)は `[fatal]` を出して即停止(`uncaughtException`/`unhandledRejection` も
  必ず出力して落とす)、**致命でない後始末**の失敗も `console.warn/error` で必ず観測可能に
  する。バッチ/CLI は各ステップをログファイルに残し、失敗時は「どのステップが / なぜ」を
  画面に出す(`errorlevel 1` だけで終わらせない)。無言フォールバック(設定不備で
  stub/no-op へ)は別途禁止(§1 / [`RULE_CODE.md`](./RULE_CODE.md) §7.1)。→ メモリ
  `feedback_no_error_swallow` / `feedback_no_silent_fallback`。

### 3.8 委譲とモデル適性

- 実装の手を委譲するときは適性で割り当てる: **網羅列挙は Haiku 総当たり + 検証、
  精密検索は構造的見落としに注意、コード書きは Codex 委託**。
  → スキル `codex-delegate` / メモリ `model-task-fit`。
- 委譲は cwd を明示し、参照は `origin/main` 最新を渡す(stale ローカル main を
  掴ませない)。**結果は §3.4 で必ず実経路裏取り**する。

---

## 4. 既知の地雷 (実害が出た操作)

抽象的な「破壊的操作は確認」(§3.2)より、**具体パターンの方がハーネスとして強い**。
以下は過去に実害が出た操作。該当したら手を止めて確認する。

- **個人環境に依存する処理を書いたら死刑。** 接続先・パス・タイミング・存在判定を
  「特定マシンの home / ユーザ名 / ディスク速度 / プロセス起動順」へ暗黙依存させない。
  「環境が違うと走ったり走らなかったりする」実装は**仕様ではなくバグ**。具体的に禁止:
  個人絶対パス(`C:\Users\<name>\…`)を実在前提で参照する/固定 sleep・固定タイムアウトで
  起動順レースに賭ける/リプレイの無い 1 回限り push に配送を委ねる。配送・初期化は
  **再送・プル・ハンドシェイクで決定化**し、パスは**設定経由で解決**する(§1「手元だけ env を
  立てれば動く状態を残さない」と同根)。〔実害 2026-06-30: goal-start inject が 500ms 固定
  push + リプレイ無しで、遅い環境だけ取りこぼし → 初回ターン不発で個人パスの transcript
  存在チェックが永久 defer しログ洪水。修正は「ptyWriter 確定後にプル + event id で dedup」〕
- **`git reset --hard` で main 同期しない。** 共有作業ツリーの別セッション
  未コミット変更を無告知破壊する。同期は `fetch` + `merge --ff-only`、事前に
  `status` clean 確認。消したら `gc` 禁止 + `fsck` で dangling blob 復元。
- **稼働中の SQLite を `cp` / `mv` で差し替えない。** WAL で開いた DB は破損する。
  反映は SQLite 書き込み経由。差し替えはプロセス停止確認後のみ(`-wal` / `-shm`
  busy = 生接続の合図)。
- **`rebase` が untracked 衝突で abort したら `git stash push -u`。**
  `mv backup/` + `rm -rf` は地雷(実害あり)。
- **main を確定する操作(ローカル統合・リリース)は worktree から実行しない。**
  main 二重 checkout 衝突で失敗する。worktree 撤去 → リポ dir
  (`<workspace-root>/<repo>`)から実行する(`gh pr merge` 自体は §3.3 の通り禁止)。
- **委譲の「green」報告で統合しない**(§3.4 と同義 — 地雷として再掲)。
- **セッションからサービスを「起動」しない。** 停止中サービスの初回起動を
  セッションが場当たりに spawn すると、終了後に残プロセス・孤児・ロック等の
  **ごみが残る**。起動は **Excubitor(ランチャー/運用コア)か人間**に任せる
  (Excubitor は detached spawn + reconcile + tree-kill でライフサイクル管理)。
  セッションがやってよいのは**起動中**サービスへの再起動/反映判定まで。例外は cwd に `dev-process.md` がある
  台帳管理下のみ(§1 / task ID で stop/restart 可能)。
- **Rancher Desktop のエンジンは moby(dockerd) 固定。containerd に切り替えない。**
  切り替えると `docker` CLI が全滅し、Infra 等の compose 世界が丸ごと
  見えなくなる(イメージ/コンテナ/volume は dockerd と containerd で別ストア)。
  「Docker のイメージ/コンテナが消えた」はまずエンジン切替を疑う。voicevox も
  moby で動き、k3s は未使用。詳細・復旧手順は skill `rancher-desktop-moby`。

> 環境固有の罠(Windows: `.ps1` は UTF-8 BOM 必須 / `.bat` は ASCII のみ /
> `TZ=Asia/Tokyo` は git-bash で UTC 化)は各メモリ・スキルを参照。

---

## 5. 関連ドキュメント

| 軸 | 正本 |
|----|------|
| 基盤(認証 / DB / 個人データ / worktree / 設定) | [`RULE.md`](./RULE.md) |
| 技術スタック選定 | [`RULE_TECH_STACK.md`](./RULE_TECH_STACK.md) |
| コーディング(SRP / 分割 / レイヤー) | [`RULE_CODE.md`](./RULE_CODE.md) |
| C++(RULE_CODE の C++ 具体化 / ツール設定 [`cpp/`](./cpp/README.md)) | [`RULE_CODE_CPP.md`](./cpp/RULE_CODE_CPP.md) |
| データスキーマ | [`RULE_DATA_SCHEMA.md`](./RULE_DATA_SCHEMA.md) |
| テスト | [`RULE_TEST.md`](./RULE_TEST.md) |
| SRE・運用 | [`RULE_SRE.md`](./RULE_SRE.md) |
| AI 開発物・セキュリティ対応 | [`RULE_AI_SECURITY.md`](./RULE_AI_SECURITY.md) |
| spec 記法(9 分類) | [`FORMAT_SPEC.md`](./FORMAT_SPEC.md) |
| API 定義書 | [`FORMAT_API.md`](./FORMAT_API.md) |
| C++ のメモリの運用の宣言 | [`FORMAT_MEMORY_ARCHITECTURE.md`](./FORMAT_MEMORY_ARCHITECTURE.md) |
| C++ の契約ファイル | [`FORMAT_CONTRACT.md`](./FORMAT_CONTRACT.md) |
| C++ の精度の宣言 | [`FORMAT_PRECISION.md`](./FORMAT_PRECISION.md) |
| 認証記法 | [`FORMAT_AUTH.md`](./FORMAT_AUTH.md) |
| レビュー(見るとき) | [`REVIEW.md`](./REVIEW.md) |

> **レビュー(`REVIEW.md` / `common/` / `web/` `local-app/` `game/`)は
> 「書いた後に見るとき」の参照として残す。** ハーネス(本ページ)は
> 「書く前に揃えるとき」の入口。両者は別軸。
