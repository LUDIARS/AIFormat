#!/bin/bash
# AIFormat のスキル・コマンド・ルールを複数のプロジェクトへ同期する
#
# Usage:
#   ./sync.sh                     # 導入済みの全プロジェクトに同期
#   ./sync.sh /path/to/project    # 指定したプロジェクトに同期 (初回の導入はこちら)
#
# 引数が無いときは、AIFormat と同じ階層にあるディレクトリのうち、CLAUDE.md に
# <!-- BEGIN AIFormat --> の区間を既に持つもの (導入済みのプロジェクト) を対象にする。
# まだ導入していないプロジェクトには、パスを引数で明示して同期する。
#
# 1 プロジェクト分の処理は sync-local.sh が行う。同期する内容はそちらの冒頭を参照。

set -euo pipefail

AIFORMAT_DIR="$(cd "$(dirname "$0")" && pwd)"
PARENT="$(dirname "$AIFORMAT_DIR")"

TARGETS=()
if [ $# -gt 0 ]; then
  TARGETS=("$@")
else
  for dir in "$PARENT"/*/; do
    dir="${dir%/}"
    [ "$dir" = "$AIFORMAT_DIR" ] && continue
    if [ -f "$dir/CLAUDE.md" ] && grep -q '<!-- BEGIN AIFormat -->' "$dir/CLAUDE.md"; then
      TARGETS+=("$dir")
    fi
  done
fi

if [ ${#TARGETS[@]} -eq 0 ]; then
  echo "同期先が無い。初回の導入は ./sync.sh /path/to/project のようにパスを指定する。"
  exit 0
fi

for TARGET in "${TARGETS[@]}"; do
  if [ ! -d "$TARGET" ]; then
    echo "[skip] $TARGET (not found)"
    continue
  fi
  bash "$AIFORMAT_DIR/sync-local.sh" "$TARGET"
  echo ""
done

echo "All done: ${#TARGETS[@]} 件"
