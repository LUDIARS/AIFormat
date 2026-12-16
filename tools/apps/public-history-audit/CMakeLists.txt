# aiformat-public-history-audit。このアプリの担当は、このディレクトリと tests/apps_public_history_audit/ の中だけを編集する。
# 移行元: scripts/github-public-history-audit.mjs の引数の解釈と main (監査そのものは aiformat_leak の history_audit.h)。

# 処理の本体。テスト (tests/apps_public_history_audit/) がリンクできるようにライブラリにしている。
# 引数 (外部由来の入力) を読むので、境界層として strict warnings を付ける (§C2.6)。
aiformat_add_library(aiformat_public_history_audit_core BOUNDARY
    BASE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/include
    SOURCES
        cli.cpp
        options.cpp
    PUBLIC_HEADERS
        ${CMAKE_CURRENT_SOURCE_DIR}/include/aiformat/public_history_audit/cli.h
        ${CMAKE_CURRENT_SOURCE_DIR}/include/aiformat/public_history_audit/options.h
    PUBLIC_LIBS
        aiformat_common    # 公開ヘッダに Expected が現れる
        aiformat_leak      # 公開ヘッダに CommandRunner が現れる
        aiformat_leak_cli) # 公開ヘッダに Console が現れる (apps/leak-scan/support/)

aiformat_add_app(aiformat_public_history_audit
    OUTPUT_NAME aiformat-public-history-audit
    SOURCES
        main.cpp
    LIBS
        aiformat_public_history_audit_core)
