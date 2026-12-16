# 技術スタックルール

LUDIARS の全プロジェクトは本ルールに従い技術を選定する。

## 共通実行環境のバージョン

すべてのプロジェクトは、開発・CI・本番で利用するランタイム、コンパイラ、
パッケージマネージャー、データベースなどの環境バージョンを `spec/setup/` に明記する。
バージョンを省略したコンテナタグ (`latest` 等) や、開発者のローカル環境へ暗黙に依存してはならない。

| 環境 | LUDIARS 標準バージョン |
|------|------------------------|
| Node.js | **24.17.0 LTS** |

Node.js を利用するプロジェクトは次の宣言を揃える。

- `.node-version` に利用する正確なパッチバージョン (`24.17.0`) を記録する。
- `package.json` の `engines.node` を `24.17.x` とする。
- CI の `node-version` と Dockerfile の Node.js イメージを `.node-version` と一致させる。
- Node.js 以外の環境も、該当する toolchain ファイルまたはコンテナタグへ正確なバージョンを固定し、
  `spec/setup/` の記載と一致させる。

## 言語選定基準

| 領域 | 言語 | 理由 |
|------|------|------|
| **サーバーサイド** | C++ / TypeScript | C++: 常駐のメモリ・実行時依存 (npm) の取り込みを減らす。TypeScript: C++ へ移す前のサービス |
| **クライアントアプリ** | Rust | パフォーマンス、型安全性、ネイティブ配布 |
| **レンダリングエンジン** | C++ | GPU パイプライン、プラットフォーム制御 |

### サーバーサイドの言語 (neco 2026-12-13)

サーバーサイドは **C++ へ移していく**。既に C++ 版へ移したサービス (Ingenium / Odeum / Curare / Discutere /
Manus / Tirocinium 等) と、移行中のサービス (Cernere 等) は C++ 版を正とする。TypeScript はまだ移していない
サービスの現行実装として残す。

- 移すときは、移行前の TypeScript 実装の挙動を踏襲する (通信の形式・認可・エラー・データの扱い)。
  変える点は、移行計画の文書 (例: Cernere `native/PORTING.md`) に違いとして書き、人間が決める。
- 移している間は、TypeScript 版と C++ 版を同じ DB / Redis に並べて動かし、経路ごとに切り替える。
  `migrations/` はどちらの版からも同じ規則 (RULE.md §2) で適用する。
- UI (Web フロントエンド) は移さない。下の「フロントエンド (Web)」のまま。
- C++ のコードとビルド定義は [`RULE_CODE_CPP.md`](./cpp/RULE_CODE_CPP.md) に従う。

## サーバーサイド C++ スタック

| 分類 | 技術 |
|------|------|
| 言語 | C++20 以上 (RULE_CODE_CPP §C4.1) |
| ビルド | CMake 3.24 以上 |
| ハードニング | Lorica (`lorica_harden_target`、外部由来の入力は `Lorica::boundary` の上限で受ける) |
| サーバ基盤 | Portus (C++ 版) / Lapilli native。サービスごとに必要な部品だけを使う |
| HTTP / WebSocket | Portus の `http` / `ws`、または Lapilli 経由の Boost.Asio / Beast |
| データベース | PostgreSQL (libpq、パラメータ付きの SQL)。ORM は使わない |
| セッション / キャッシュ | Redis (Portus の `redis` などの RESP2 クライアント) |
| 暗号 | OpenSSL 3 |
| JSON | Portus の `json` / nlohmann_json (Lapilli 経由) |
| 外向き HTTPS・AWS | Portus の `net` / `aws` |

- Portus と Lorica は、サービスごとに必要なものを使う (全部品の取り込みを義務にしない)。
- 依存は上の表と、サービスの移行計画に書いて固定した版に限る。Drizzle / Hono / ioredis などの
  TypeScript の部品を C++ で置き換えるライブラリ (ORM・Web フレームワーク等) は足さない。

## サーバーサイド共通スタック (TypeScript)

C++ へ移す前のサービスの現行実装。

| 分類 | 技術 |
|------|------|
| Web フレームワーク | Hono |
| HTTP サーバー | @hono/node-server |
| ORM | Drizzle ORM |
| データベース | PostgreSQL |
| セッション / キャッシュ | Redis (ioredis) |
| 認証 | jsonwebtoken + bcryptjs |
| バリデーション | Zod |
| ランタイム | Node.js 24.17.0 LTS |

### 常駐プロセスの起動形 (事前コンパイル JS のみ)

常駐するサーバ・ワーカーは **事前コンパイルした JS を `node <js>` で直接起動する**
(neco 2026-10-12、全サービス共通)。

- ビルド (TypeScript → `dist/` への事前コンパイル) は Excubitor の `build_command` で起動前に行い、
  `command` は `node dist/<entry>.js` (必要なら `--env-file-if-exists=.env` 等の node フラグ) だけにする。
- `command` と、その中から呼ぶ script に **tsx / `tsx watch` / npm (`npm run` / `npm start`) /
  `node --run` / `vite preview` を挟まない**。
- tsx はテストと一回限りの CLI (セットアップスクリプト等) だけで使う。コード変更の反映は
  Excubitor の再起動 (build_command → command) で行い、ファイル監視による自動再起動は使わない。

理由 (本社 Windows での実測、Node 24):

| 起動形 | 常駐プロセス | 上乗せ (private) |
|--------|--------------|------------------|
| `node dist/x.js` | node 1 本 | なし (Node 単体の下限は 25〜30MB、RSS 60MB) |
| `node --run start` | node(--run) → cmd.exe → node | 約 30MB (node 1 本余分) |
| `npm run start` | npm-cli(node) → cmd.exe → node | 約 60MB |
| `tsx x.ts` | tsx 親 node → 子 node + esbuild.exe | 約 135MB (親 56 + ローダー 18 + esbuild 61) |

Node の V8 フラグ (`--max-semi-space-size` / `--jitless` 等) では下限は下がらない。
TypeScript を bundle するときは、共有ライブラリ (Hono 等) が 1 コピーになるよう entry をまとめて
splitting し、native addon (better-sqlite3 等) は external にして出力先から解決できる
`node_modules` に入れる。`import.meta.url` 基準のパスは `dist/` からソース基準へ戻して組み立てる。
適用例: VGA-GLAB/GLAB-Hub (`scripts/build-server.mjs`、`startup/runtime-paths.ts`)。

## フロントエンド (Web)

LUDIARS ファミリーの Web サービスはすべて **SPA (Single Page Application)** 構成とする。

| 分類 | 技術 |
|------|------|
| フレームワーク | React 19 |
| ルーティング | React Router 7 (BrowserRouter) |
| 言語 | TypeScript |
| ビルド | Vite |
| リアルタイム通信 | WebSocket (常時接続セッション) |
| 破壊的操作 | WS module_request 経由 (REST は読み取り専用) |
| 本番配信 | Nginx (SPA fallback + API/WS リバースプロキシ) |

## Foundation (共通 UI デザインシステム)

LUDIARS の全 Web フロントエンド (Ars, Schedula, Cernere 等) は **Foundation** デザインシステムに従う。

### デザイントークン (CSS Custom Properties)

全プロジェクトで以下の CSS 変数を共有する。`global.css` または `index.css` の `:root` で定義する。

| カテゴリ | 変数 | 用途 |
|---------|------|------|
| 背景 | `--bg`, `--bg-surface`, `--bg-surface-2` | レイヤー階層 |
| テキスト | `--text`, `--text-muted` | 本文 / 補助 |
| ボーダー | `--border` | 区切り線 |
| アクセント | `--accent`, `--accent-hover` | プライマリアクション |
| セマンティック | `--green`, `--orange`, `--red`, `--purple`, `--pink` | 状態表示 |
| 角丸 | `--radius`, `--radius-sm` | コンポーネント |

### スタイリング

| 分類 | 技術 |
|------|------|
| CSS フレームワーク | Tailwind CSS 4 (`@tailwindcss/vite`) |
| コンポーネント | インラインスタイル (`style={{ ... }}`) + Tailwind ユーティリティ |
| テーマ | ダークテーマ基本。CSS 変数で制御 |

### モバイル対応 (スマホ縦画面)

全 Web サービスはスマホ縦画面 (portrait) に対応する。

| ブレークポイント | 用途 |
|----------------|------|
| `max-width: 767px` | モバイル (スマホ縦画面) |
| `max-width: 1024px` | タブレット |
| `min-width: 768px` | デスクトップ |

モバイル UI の原則:
- **タッチ操作前提**: ボタンは最低 44px タッチターゲット
- **ドロワー / ボトムシート**: サイドバーの代替
- **FAB (Floating Action Button)**: 主要アクション
- **スワイプ / スクロール**: パネル切り替え
- React Flow のノードキャンバスはピンチズーム・パンで操作

### ダブルタップによるページズーム

LUDIARS の Web サービスは、**ダブルタップによるブラウザのページズームを原則無効**とする
(neco 2026-10-20)。連続タップで操作中に画面が拡大することを防ぐ。

- 各サービスの全ページで読み込む共通 CSS に `html { touch-action: manipulation; }` を設定する。
  ログイン画面や別文書の iframe も、それぞれの所有サービスで適用する。
- 通常のスクロールとピンチズームは維持する。`user-scalable=no`、`maximum-scale=1`、
  全体への `touch-action: none` や全タッチイベントの `preventDefault()` で代用しない。
- キャンバス等のアプリ独自ジェスチャーは、その領域の仕様で定義する。例外が必要な場合は
  対象・目的・代替操作をサービスの仕様へ記録し、ブラウザのページズームと区別する。
- 新規画面・共通シェルの変更時に適用を確認する。既存サービスへの適用は個別に確認し、
  このルールの追加だけで全サービスを適用済みと扱わない。
- レビューでは共通 CSS の適用範囲と例外、実機確認では連続タップ・スクロール・ピンチズームを確認する。
  CSS 配信の確認と実機でのジェスチャー確認を区別して記録する。

根拠: [W3C Pointer Events — touch-action](https://www.w3.org/TR/pointerevents2/#the-touch-action-css-property)。

## DB アクセスルール

TypeScript のサービスは **Drizzle ORM** を使用する。C++ のサービスは libpq でパラメータ付きの SQL を発行し、
ハンドラから直接 SQL を書かずにリポジトリ層 (DB アクセスをまとめた層) を経由する。

- スキーマ定義は `src/db/schema.ts` に `pgTable` で記述する
- DB アクセスは必ず **リポジトリ層** (`src/db/repository.ts`) を経由する。ルートハンドラから直接 Drizzle を呼ばない
- 型は `typeof table.$inferSelect` / `$inferInsert` で推論する
- GIN インデックス等 Drizzle で表現できないものは `migrations/` の SQL で定義する
- Drizzle Studio (`npx drizzle-kit studio`) を DB 閲覧ツールとして使用可能

## 共有インフラ

LUDIARS の全サービスは共有インフラ ([LUDIARS/Infra](https://github.com/LUDIARS/Infra)) の PostgreSQL / Redis を使用できる。

- PostgreSQL: サービスごとにデータベースを分離（`cernere`, `schedula`, `curare` 等）
- Redis: DB 番号で分離（`/0`, `/1`, `/2` 等）
- MinIO: Curare 等オブジェクトストレージが必要なサービスのみ使用
- DB 閲覧: pgweb (`http://localhost:8081`) または Drizzle Studio

各サービスの `docker-compose.yaml` は DB/Redis を含めない（外部前提）。単体運用が必要な場合は `docker-compose.standalone.yaml` を重ねて使用する。

## 環境変数・起動管理

### Excubitor Vault

シークレットを含む環境変数は Excubitor Vault に登録し、Excubitor がサービス起動時に env として
注入する (正本: Excubitor `spec/feature/vault.md`)。`.env` は作らない。

> 以下の Infisical + `@cernere/env-cli` の手順は 2026-09-30 に Vault へ置き換えた旧方式で、
> 移行前のサービスの参照用に残す。新規サービスでは使わない。

```bash
npm run env:setup        # Infisical 初回設定
npm run env:initialize   # デフォルト値を Infisical に登録
npm run env:gen          # .env 生成
```

### Docker Compose 起動

各サービスは `npm run env:up` で Infisical → `.env` 一時生成 → `docker compose up` → `.env` 自動削除の流れで起動する。

```bash
npm run env:up                 # 開発 (ホットリロード, 外部 DB)
npm run env:up:prod            # 本番 (ビルド済みイメージ, 外部 DB)
npm run env:up:standalone      # All-in-One 本番 (DB 内蔵)
npm run env:up:standalone:dev  # All-in-One 開発 (DB 内蔵 + ホットリロード)
```

### Docker Compose ファイル構成

| ファイル | 用途 |
|---------|------|
| `docker-compose.yaml` | 基本構成（フロント + バックエンド）。DB は外部前提。`--profile dev` で開発モード |
| `docker-compose.standalone.yaml` | All-in-One 用。PostgreSQL + Redis を追加。重ねて使用 |

新規サービス作成時はこの 2 ファイル構成に従う。

## npm scripts クロスプラットフォームルール

npm scripts は Windows (cmd.exe) と Linux/macOS (bash) の両方で動作する記法を使用する。

### 依存パッケージの脆弱性修正

すべての npm プロジェクトは、非破壊範囲の既知脆弱性を修正する共通スクリプトを持つ。

```json
{
  "scripts": {
    "audit:fix": "npm audit fix --ignore-scripts"
  }
}
```

- 通常の修正では `npm run audit:fix` を使用し、`package-lock.json` の差分と残存脆弱性を確認する。
- `npm audit fix --force` はメジャーバージョン更新を含み得るため、影響確認とテストを行う場合だけ明示する。
- ワークスペース横断の実行には Castra の `scripts/npm-audit-fix.mjs` を使用する。
- CVE の定期検知と記録は [`script_design/DEP_AUDIT.md`](./script_design/DEP_AUDIT.md) の責務とし、
  本スクリプトは検知結果の修正だけを担う。

### 禁止パターンと代替

| 禁止 | 理由 | 代替 |
|------|------|------|
| `cmd1 & cmd2 & wait` | `&` バックグラウンド実行は bash 専用 | `concurrently` パッケージを使用 |
| `cd dir && cmd` | `&&` は動くが `cd` のスコープが環境依存 | ツール側の `--workdir` オプション、または環境変数で制御 |
| シングルクォート `'...'` | cmd.exe はシングルクォートを認識しない | ダブルクォート `\"...\"` にエスケープ |
| `$(cmd)` コマンド置換 | bash 専用 | 環境変数または設定ファイルで事前定義 |
| `export VAR=val` | bash 専用 | `dotenv-cli` で `.env` から読み込み |
| `source .env` / `. .env` | bash 専用 | `dotenv-cli` で `.env` から読み込み |
| `set -a` | bash 専用 | `dotenv-cli` で `.env` から読み込み |

### 推奨ツール

| 用途 | ツール |
|------|--------|
| 並列実行 | `concurrently` (`-n name1,name2 -c color1,color2`) |
| 環境変数注入 | `dotenv-cli` (`dotenv-cli -- cmd`) |
| ディレクトリ変更 | ツールの `--workdir` オプション (例: `cargo watch --workdir dir`) |

### 記述例

```json
{
  "dev:full": "concurrently -n vite,axum -c cyan,green \"npm run dev\" \"npm run dev:server\"",
  "dev": "npm run env:env && npx dotenv-cli -- npm run dev:full",
  "dev:server": "cargo watch --workdir src-tauri -x \"run --features web-server\""
}
```

## クライアントアプリ

| 分類 | 技術 |
|------|------|
| デスクトップ | Tauri (Rust + React) |
| CLI ツール | Rust (clap) |
| レンダリング | C++ (Vulkan / WebGL) |
