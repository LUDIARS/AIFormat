# AIFormat

LUDIARS 全リポジトリ共通の設計ルール・レビューフォーマットの正本。

## 入口 (作業開始時に読む)

- [`HARNESS.md`](./HARNESS.md) — **作業開始時にまず読む**。設定 / コード配置 /
  作業の進め方の 3 軸を点検し、各正本へ降りるためのハーネス(枠組み)。
  デイリーレビューに頼らず「書く前に揃える」ための入口。

## ルール (書くとき)

基盤・スタック:

- [`RULE.md`](./RULE.md) — 基盤設計ルール (認証 / DB マイグレーション / マイクロサービス / 個人データ / worktree / GitHub リリース運用)
- [`RULE_TECH_STACK.md`](./RULE_TECH_STACK.md) — 技術スタック選定

観点別の実装規約 (4 観点):

- [`RULE_CODE.md`](./RULE_CODE.md) — **コーディング** (第 I 部: プロジェクトごとの宣言 / 第 II 部: 全プロジェクト共通の基本ルール)
  - [`cpp/RULE_CODE_CPP.md`](./cpp/RULE_CODE_CPP.md) — **C++** (RULE_CODE の C++ 具体化: Concept / Praesidium / テスト / ビルド基盤 / 失敗の型 / 所有権 / 決定性 / API 衛生 / 機械担保)
  - [`cpp/`](./cpp/README.md) — C++ ツール設定の正本 (`.clang-format` / `.clang-tidy` / `.editorconfig` / `LudiarsCxxBaseline.cmake` / 規則表 `rules/cpp-rules.mjs`)
- [`RULE_DATA_SCHEMA.md`](./RULE_DATA_SCHEMA.md) — **データスキーマ** (種類分類 / 保存先 / 保護要否を spec に整備)
- [`RULE_TEST.md`](./RULE_TEST.md) — **テスト** (リリース前のローカル検証必須 / アーキ別にコンテンツごとのテスト設計 / テスト充実度を品質基準に)
- [`RULE_SRE.md`](./RULE_SRE.md) — **SRE・運用** (種別別の運用 watchpoint / ヘルスチェック `/api/health` / Issue 報告)

横断ポリシー:

- [`RULE_AI_SECURITY.md`](./RULE_AI_SECURITY.md) — **AI 開発物とセキュリティ対応** (AIFormat の体系と Cernere 軸の配置 / AI 開発物の範囲・検収・公開境界・ライセンス / 予防・検知・重大度別の対応・漏洩時手順)

## レビュー (見るとき)

- [`REVIEW.md`](./REVIEW.md) — レビュー全体の入口
- [`prompt/`](./prompt/) — 実行プロンプト集 (フルレビュー / PR 差分レビュー / 仕様欠落検知・spec 自動生成)
- [`script_design/`](./script_design/) — 機械解析スクリプトの設計 (ローカル検証ゲート / Anatomia 計装の振り分けと検知ロジック)
- [`scripts/LEAK_CHECKER.md`](./scripts/LEAK_CHECKER.md) — ローカル漏洩走査と GitHub public/private 境界監査
- [`scripts/REPOSITORY_RESET.md`](./scripts/REPOSITORY_RESET.md) — 公開リポジトリの履歴の打ち直し (旧リポジトリを非公開の控えにし、同名で作り直す)。
  進め方は [`skills/github-history-migration/`](./skills/github-history-migration/SKILL.md)、引き継ぎの仕様は [`spec/feature/repository-reset-handoff.md`](./spec/feature/repository-reset-handoff.md)
- [`tools/`](./tools/README.md) — C++ の道具 (leak checker、リポジトリの状態一覧、UTF-8 BOM の検査) のビルドとテスト
- `common/REVIEW_*.md` — 共通レビューフォーマット (設計 / コード品質 / 脆弱性・サプライチェーン / 品質保証 / AI 活用 / 未実装)
- `web/` `local-app/` `game/` — スタイル別レビューフォーマット

## フォーマット

- [`FORMAT_SPEC.md`](./FORMAT_SPEC.md) — 仕様書記法 (spec/ の標準9分類 data/domains/faq/feature/interface/knowledge/plan/setup/test、拡張可能な分類、ドキュメント充実度)
- [`FORMAT_LKF.md`](./FORMAT_LKF.md) — 知識カード、原文、有向辺の交換形式（LKF 0.1）
- [`FORMAT_LKF_CARD.md`](./FORMAT_LKF_CARD.md) — LKF に入れる論文カードの原文（Markdown）の雛形と、取得役の書き方
- [`skills/lkf-paper-card/`](./skills/lkf-paper-card/SKILL.md) — 論文カードを雛形どおりに作る手順と決め方 (Grok など外部の取得役に貼って渡す)
- [`FORMAT_AUTH.md`](./FORMAT_AUTH.md) — 認証記法
- [`FORMAT_UX.md`](./FORMAT_UX.md) — プロダクトの問題と価値を定義し、Anatomia / Praeforma が共通参照する UX 定義書
- [`FORMAT_CC_HARNESS.md`](./FORMAT_CC_HARNESS.md) — Cc ハーネスの設定・受入条件・実観測 (実装の正本は Concordia)
- [`FORMAT_HANDBOOK.md`](./FORMAT_HANDBOOK.md) — 利用者向け説明の原稿・画面対応・公開更新の共通契約
- [`examples/core-domain-task/`](./examples/core-domain-task/README.md) — UX → ドメイン → 契約 → 版付き証跡の参照サンプル

## サービス間のプロトコル

- [`protocol/`](./protocol/README.md) — 複数のサービスが同じ意味で読み書きする契約の正本 (UX 参照読取 / consumer の受け入れ条件 / Praeforma の保存形式 / UX 価値の対話)

## 配布

- `sync.sh` / `sync-local.sh` — 直下の `RULE*.md` を各プロジェクトの `CLAUDE.md` へ埋め込み、スキルとコマンドを `aiformat-` の名前で配る。
  手順は [`spec/setup/rule-distribution.md`](./spec/setup/rule-distribution.md)、書き換える範囲は [`spec/interface/rule-distribution.md`](./spec/interface/rule-distribution.md)。
- C++ のツール設定は sync では配らない。手順は [`cpp/README.md`](./cpp/README.md)。

## このリポジトリ自身の仕様

- [`spec/`](./spec/) — AIFormat 自身の仕様 ([`FORMAT_SPEC.md`](./FORMAT_SPEC.md) に従う)。
  `feature/` (機能)、`interface/` (配布の契約と、再利用ワークフローの呼び出し契約)、`data/` (扱うデータ)、`setup/` (配布とローカル検証)、
  `test/` (テストの概要)、`domains/` (コードの帰属)、`knowledge/` (発生した問題の記録)、`plan/`・`tasks/` (作業文書)
