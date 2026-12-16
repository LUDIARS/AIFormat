# aiformat-public-leak-audit。このアプリの担当は、このディレクトリと tests/apps_public_leak_audit/ の中だけを編集する。
# 移行元: scripts/github-public-leak-audit.mjs。

# 処理の本体。テスト (tests/apps_public_leak_audit/) がリンクできるようにライブラリにしている。
# 引数と git / gh の出力 (外部由来の入力) を読むので、境界層として strict warnings を付ける (§C2.6)。
aiformat_add_library(aiformat_public_leak_audit_core BOUNDARY
    BASE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/include
    SOURCES
        audit.cpp
        cli.cpp
        options.cpp
        report.cpp
    PUBLIC_HEADERS
        ${CMAKE_CURRENT_SOURCE_DIR}/include/aiformat/public_leak_audit/audit.h
        ${CMAKE_CURRENT_SOURCE_DIR}/include/aiformat/public_leak_audit/cli.h
        ${CMAKE_CURRENT_SOURCE_DIR}/include/aiformat/public_leak_audit/options.h
    PUBLIC_LIBS
        aiformat_common    # 公開ヘッダに Expected・Json が現れる
        aiformat_leak      # 公開ヘッダに Repository・Finding などが現れる
        aiformat_leak_cli) # 公開ヘッダに Console が現れる (apps/leak-scan/support/)

aiformat_add_app(aiformat_public_leak_audit
    OUTPUT_NAME aiformat-public-leak-audit
    SOURCES
        main.cpp
    LIBS
        aiformat_public_leak_audit_core)
