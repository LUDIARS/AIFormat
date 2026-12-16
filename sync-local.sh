#!/bin/bash
# AIFormat のスキル・コマンド・ルールを 1 つのプロジェクトへ同期する
#
# Usage:
#   # カレントディレクトリに同期 (どのプロジェクトからでも実行可能)
#   bash /path/to/AIFormat/sync-local.sh
#
#   # 対象を指定して同期
#   ./sync-local.sh /path/to/target
#
# 同期する内容:
#   - .claude/skills/aiformat-*/SKILL.md   スキル (AIFormat の同名フォルダの写し)
#   - .claude/commands/aiformat-*.md       コマンド
#   - CLAUDE.md の <!-- BEGIN AIFormat --> 〜 <!-- END AIFormat --> 区間
#       直下の RULE*.md の全文。C++ を使うプロジェクトには cpp/RULE_CODE_CPP.md も加える。
#
# C++ を使うかどうかは、対象の 3 階層以内に CMakeLists.txt があるかで判定する。
# 判定を上書きするには AIFORMAT_CPP=1 (加える) / AIFORMAT_CPP=0 (加えない) を指定する。
#
# aiformat- で始まるスキルとコマンドは、この同期が所有する。AIFormat から無くなったものは
# 対象からも削除する。プロジェクト固有のスキルに aiformat- で始まる名前を付けないこと。

set -euo pipefail

AIFORMAT_DIR="$(cd "$(dirname "$0")" && pwd)"
TARGET="${1:-$(pwd)}"
TARGET="$(cd "$TARGET" && pwd)"

if [ "$TARGET" = "$AIFORMAT_DIR" ]; then
  echo "[skip] AIFormat 自身には同期しない"
  exit 0
fi

SKILLS_DIR="$AIFORMAT_DIR/.claude/skills"
COMMANDS_DIR="$AIFORMAT_DIR/.claude/commands"
PROJECT_NAME="$(basename "$TARGET")"

echo "AIFormat sync → $PROJECT_NAME ($TARGET)"

# --- スキル: .claude/skills/aiformat-<name>/SKILL.md ---
mkdir -p "$TARGET/.claude/skills"

# 旧形式 (aiformat-<name>.md を直接置く形。スキルとして読み込まれない) を取り除く
legacy=0
for old in "$TARGET/.claude/skills"/aiformat-*.md; do
  [ -f "$old" ] || continue
  rm "$old"
  legacy=$((legacy + 1))
done

# AIFormat から無くなったスキルを取り除く
removed=0
for dir in "$TARGET/.claude/skills"/aiformat-*/; do
  [ -d "$dir" ] || continue
  name="$(basename "$dir")"
  if [ ! -f "$SKILLS_DIR/$name/SKILL.md" ]; then
    rm -r "$dir"
    removed=$((removed + 1))
  fi
done

count=0
for dir in "$SKILLS_DIR"/aiformat-*/; do
  [ -f "$dir/SKILL.md" ] || continue
  name="$(basename "$dir")"
  rm -rf "$TARGET/.claude/skills/$name"
  cp -R "$dir" "$TARGET/.claude/skills/$name"
  count=$((count + 1))
done
echo "  Skills: $count 件 → .claude/skills/aiformat-*/SKILL.md (旧形式 $legacy 件、廃止 $removed 件を削除)"

# --- コマンド: .claude/commands/aiformat-<name>.md ---
mkdir -p "$TARGET/.claude/commands"

for old in "$TARGET/.claude/commands"/aiformat-*.md; do
  [ -f "$old" ] || continue
  name="$(basename "$old")"
  [ -f "$COMMANDS_DIR/${name#aiformat-}" ] || rm "$old"
done

cmd_count=0
for cmd in "$COMMANDS_DIR"/*.md; do
  [ -f "$cmd" ] || continue
  cp "$cmd" "$TARGET/.claude/commands/aiformat-$(basename "$cmd")"
  cmd_count=$((cmd_count + 1))
done
echo "  Commands: $cmd_count 件 → .claude/commands/aiformat-*.md"

# --- ルール: CLAUDE.md の AIFormat 区間 ---
uses_cpp=0
case "${AIFORMAT_CPP:-auto}" in
  1) uses_cpp=1 ;;
  0) uses_cpp=0 ;;
  *)
    if [ -n "$(find "$TARGET" -maxdepth 3 -name CMakeLists.txt \
        -not -path '*/node_modules/*' -not -path '*/.git/*' -print -quit)" ]; then
      uses_cpp=1
    fi
    ;;
esac

RULES=("$AIFORMAT_DIR"/RULE*.md)
if [ "$uses_cpp" = 1 ]; then
  RULES+=("$AIFORMAT_DIR/cpp/RULE_CODE_CPP.md")
fi

CLAUDE_MD="$TARGET/CLAUDE.md"
TMP="$(mktemp)"
trap 'rm -f "$TMP"' EXIT

# 既存の AIFormat 区間を除いた本文を作る (sed -i は GNU と BSD で書式が違うので使わない)
if [ -f "$CLAUDE_MD" ]; then
  # 末尾の空行は落とす (同期のたびに空行が 1 行ずつ増えるのを防ぐ)
  awk '
    /<!-- BEGIN AIFormat -->/ { skip = 1; next }
    /<!-- END AIFormat -->/   { skip = 0; next }
    skip { next }
    /^[[:space:]]*$/ { blank = blank $0 "\n"; next }
    { printf "%s", blank; blank = ""; print }
  ' "$CLAUDE_MD" > "$TMP"
fi

{
  echo ""
  echo "<!-- BEGIN AIFormat -->"
  echo "# AIFormat Rules"
  echo ""
  for rule in "${RULES[@]}"; do
    [ -f "$rule" ] || continue
    echo "## $(basename "$rule" .md)"
    echo ""
    cat "$rule"
    echo ""
  done
  echo "<!-- END AIFormat -->"
} >> "$TMP"

cat "$TMP" > "$CLAUDE_MD"

if [ "$uses_cpp" = 1 ]; then
  echo "  CLAUDE.md: ルール ${#RULES[@]} 件を埋め込み (C++ ルールを含む)"
else
  echo "  CLAUDE.md: ルール ${#RULES[@]} 件を埋め込み (C++ ルールは含めない)"
fi
echo "Done."
