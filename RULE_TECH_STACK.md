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
| **サーバーサイド** | C++ | 常駐のメモリと、実行時依存 (npm) の取り込みを減らす |
| **画面 (Web)** | 自由 | 中身は宣言で書き、判断と権限はバックエンドが持つ (下の「画面 (Web)」) |
| **クライアントアプリ** | Rust | パフォーマンス、型安全性、ネイティブ配布 |
| **レンダリングエンジン** | C++ | GPU パイプライン、プラットフォーム制御 |
| **開発用の道具** | C++ | 実行時依存 (npm) を持たない。Node.js のまま残すのは、Claude Code の hook が使うものと、npm パッケージに依存しない履歴移行ツールだけ (2026-12-16) |

### サーバーサイドの言語

サーバーサイドは **C++** で書く (neco 2026-12-13 に移行を決定、2026-12-16 に TypeScript 向けの規約を廃止)。
TypeScript の実装が残っているサービスは C++ へ移す対象であり、TypeScript のサーバーサイドを新しく作らない。

- 移すときは、移行前の実装の挙動を踏襲する (通信の形式・認可・エラー・データの扱い)。
  変える点は、移行計画の文書 (例: Cernere `native/PORTING.md`) に違いとして書き、人間が決める。
- 移している間は、移行前の版と C++ 版を同じ DB / Redis に並べて動かし、経路ごとに切り替える。
  `migrations/` はどちらの版からも同じ規則 (RULE.md §2) で適用する。
- Web サービスの画面を作る言語は決めない (neco 2027-01-01)。サーバーサイドを C++ にすることは、画面を書き直す理由にならない。下の「画面 (Web)」に従う。
- C++ のコードとビルド定義は [`RULE_CODE_CPP.md`](./cpp/RULE_CODE_CPP.md) に従う。

## サーバーサイド C++ スタック

| 分類 | 技術 |
|------|------|
| 言語 | C++23 以上 (C++23 が下限。RULE_CODE_CPP §C4.1)。コンパイラは clang と MSVC を想定する (§C4.11) |
| ビルド | CMake 3.24 以上 |
| ハードニング | Lorica (`lorica_harden_target`、外部由来の入力は `Lorica::boundary` の上限で受ける) |
| 契約 | Lorica (`Lorica::contracts`。RULE_CODE_CPP §C5.9) |
| サーバ基盤 | Portus (C++ 版) / Lapilli native。サービスごとに必要な部品だけを使う |
| HTTP / WebSocket | Portus の `http` / `ws`、または Lapilli 経由の Boost.Asio / Beast |
| サービス間の通信 | バイナリの独自フレーム ([`protocol/service-transport.md`](./protocol/service-transport.md))。同じ PC は IPC (両端が許せば共有メモリ)、別の PC は WebSocket (wss) で運び、どちらも TLS 1.3 の相互認証で相手を確かめる。フレーム、CBOR、チェーンは Portus の共通の核を、接続は Celeritas を使う。サービスごとに実装しない |
| データベース | PostgreSQL (libpq、パラメータ付きの SQL)。ORM は使わない |
| セッション / キャッシュ | Redis (Portus の `redis` などの RESP2 クライアント) |
| 暗号 | OpenSSL 3 |
| JSON | Portus の `json` / nlohmann_json (Lapilli 経由) |
| 外向き HTTPS・AWS | Portus の `net` / `aws` |

- Portus と Lorica は、サービスごとに必要なものを使う (全部品の取り込みを義務にしない)。
- 依存は上の表と、サービスの移行計画に書いて固定した版に限る。ORM や Web フレームワークなどの
  ライブラリは足さない。

## 画面 (Web)

Web サービスの画面は、**[MONAD](./FORMAT_MONAD.md)** の宣言 (シーンとパーツに分けた JSON) で書く ([`FORMAT_SCREEN.md`](./FORMAT_SCREEN.md)、neco 2027-01-01)。
サービス自身の画面も、個人が作り替える画面 (カスタマイズドフロントエンド) も同じ書式とする。

**宣言を描くレンダラと、宣言で書けない部分を作る言語、フレームワーク、ビルドの道具は自由とする** (neco 2027-01-01「フロントの実装は自由言語」)。
React と TypeScript も使ってよい。

この章は、Tauri のデスクトップアプリには掛からない (neco 2027-01-01)。デスクトップの画面は、下の「クライアントアプリ」のとおり React のままとする。

| 分類 | 技術 |
|------|------|
| 画面の中身 | MONAD の宣言 (`monad/screens/` の `*.app.json` `*.scene.json` `*.part.json`) |
| レンダラ、宣言で書けない部分 | 言語も道具も自由。守る物は [`FORMAT_SCREEN.md` §8](./FORMAT_SCREEN.md#レンダラが守る物) |
| 通信 | HTTPS の JSON と WebSocket。口は [`FORMAT_SCREEN.md` §7](./FORMAT_SCREEN.md#7-画面の口) |
| 操作の権限 | サーバが操作ごとに確かめる。画面は出し分けるだけで、守りにしない |
| 配信 | C++ のサーバが、外枠の HTML、レンダラ (変換が要る言語なら、変換した後のファイル)、宣言を同じオリジンから配る |

- 今ある画面を宣言へ移すかどうかと順番は、サービスごとに決める。使っている言語は、移す理由にも、残す理由にもしない。
- 画面を置き換えた時は、新しい画面が本番で動いた後に、前の画面を消す。
- ログイン、印刷、ゲームやキャンバスの画面など、宣言の対象にしない物は
  [`FORMAT_SCREEN.md` §8](./FORMAT_SCREEN.md#8-配り方と対象にしない物) に従う。

## Foundation (共通 UI デザインシステム)

LUDIARS の全 Web の画面 (Ars, Schedula, Cernere 等) は **Foundation** デザインシステムに従う。

### デザイントークン (CSS Custom Properties)

全プロジェクトで以下の CSS 変数を共有する。共通 CSS の `:root` で定義する。

| カテゴリ | 変数 | 用途 |
|---------|------|------|
| 背景 | `--bg`, `--bg-surface`, `--bg-surface-2` | レイヤー階層 |
| テキスト | `--text`, `--text-muted` | 本文 / 補助 |
| ボーダー | `--border` | 区切り線 |
| アクセント | `--accent`, `--accent-hover`, `--on-accent` | プライマリアクションと、その上の文字 |
| セマンティック | `--green`, `--orange`, `--red`, `--purple`, `--pink` | 状態表示 |
| 角丸 | `--radius`, `--radius-sm` | コンポーネント |

### スタイリング

| 分類 | 技術 |
|------|------|
| CSS | 書き方とフレームワークは自由 |
| コンポーネント | MONAD の画面のパーツと要素。色と角丸は上の CSS 変数で決める |
| テーマ | ダークテーマ基本。CSS 変数で制御 |

Tauri のデスクトップアプリの画面は、Tailwind CSS 4 (`@tailwindcss/vite`) とインラインスタイル (`style={{ ... }}`) を使う。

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
- ノードキャンバスはピンチズーム・パンで操作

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

サービスは libpq でパラメータ付きの SQL を発行する。ORM は使わない。

- DB アクセスは必ず **リポジトリ層** (DB アクセスをまとめた層) を経由する。ハンドラから直接 SQL を書かない
- スキーマの変更は `migrations/` の SQL で定義する ([`RULE.md`](./RULE.md) §2)

## 共有インフラ

LUDIARS の全サービスは共有インフラ ([LUDIARS/Infra](https://github.com/LUDIARS/Infra)) の PostgreSQL / Redis を使用できる。

- PostgreSQL: サービスごとにデータベースを分離（`cernere`, `schedula`, `curare` 等）
- Redis: DB 番号で分離（`/0`, `/1`, `/2` 等）
- MinIO: Curare 等オブジェクトストレージが必要なサービスのみ使用
- DB 閲覧: pgweb (`http://localhost:8081`)

各サービスの `docker-compose.yaml` は DB/Redis を含めない（外部前提）。単体運用が必要な場合は `docker-compose.standalone.yaml` を重ねて使用する。

## 環境変数・起動管理

### Excubitor Vault

シークレットを含む環境変数は Excubitor Vault に登録し、Excubitor がサービス起動時に env として
注入する (正本: Excubitor `spec/feature/vault.md`)。`.env` は作らない。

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
| `export VAR=val` | bash 専用 | 起動時に注入された env を使う (上の「Excubitor Vault」) |
| `source .env` / `. .env` | bash 専用。`.env` は作らない | 同上 |
| `set -a` | bash 専用 | 同上 |

### 推奨ツール

| 用途 | ツール |
|------|--------|
| 並列実行 | `concurrently` (`-n name1,name2 -c color1,color2`) |
| ディレクトリ変更 | ツールの `--workdir` オプション (例: `cargo watch --workdir dir`) |

### 記述例

```json
{
  "dev:full": "concurrently -n vite,axum -c cyan,green \"npm run dev\" \"npm run dev:server\"",
  "dev:server": "cargo watch --workdir src-tauri -x \"run --features web-server\""
}
```

## クライアントアプリ

| 分類 | 技術 |
|------|------|
| デスクトップ | Tauri (Rust + React) |
| CLI ツール | Rust (clap) |
| レンダリング | C++ (Vulkan / WebGL) |
