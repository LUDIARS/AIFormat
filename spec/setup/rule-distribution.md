---
type: setup
title: 共通規約の直接参照への移行
service: aiformat
domain: rule-distribution
---

# 共通規約の直接参照への移行

プロジェクトごとに次の順で移行する。AIFormat の更新だけでは既存のコピーは消えない。

旧コマンドは移行中の起動処理を止めないため、廃止案内を標準エラーに出して正常終了する。引数を無視し、ファイルを作成・更新しない。
終了コードでは規約の適用を確認できない。従来の生成物を必要とする処理は、直接参照に切り替えてから更新する。

1. 旧 `sync.sh` / `sync-local.sh` の呼び出し元を確認し、定期実行やセットアップから外す。
2. 使用中の `CLAUDE.md` や `AGENTS.md` に次の参照を加える。プロジェクト固有の指示は維持する。

   > 共通規約は [AIFormat の入口](https://github.com/LUDIARS/AIFormat/blob/main/HARNESS.md) と
   > [索引](https://github.com/LUDIARS/AIFormat/blob/main/README.md) から作業対象の正本を読む。

3. 新しいセッションで、旧コピーに頼らず [参照契約](../interface/rule-distribution.md) のとおり本文を開けるか確認する。
   読めなければ移行を止め、参照権限や利用可能な AIFormat のチェックアウトを確認する。
4. 直接参照を確認したプロジェクトから旧 `<!-- BEGIN AIFormat -->` と `<!-- END AIFormat -->` の区間を点検する。
   固有の追記を退避して残し、配布由来と確認できた部分だけを削除する。区間が不明確なら保留する。
5. `.claude/skills/` と `.claude/commands/` では利用者・呼び出し元と代替手順を確認してから旧コピーを個別に外す。
   `aiformat-` という名前だけで一括削除しない。差分で固有の内容が保たれたことを確認し、手順 3 を再実施する。
