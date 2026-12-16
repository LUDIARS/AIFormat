# aiformat-leak-scan。このアプリの担当は、このディレクトリと tests/apps_leak_scan/ の中だけを編集する。
# 移行元: scripts/env-leak-checker.mjs の CLI の部分。GUI (serve) は移していない。

# leak checker の 3 つのアプリが共有する CLI の補助 (aiformat_leak_cli)。
add_subdirectory(support)

# 処理の本体。テスト (tests/apps_leak_scan/) がリンクできるようにライブラリにしている。
# 引数と語ファイル (外部由来の入力) を読むので、境界層として strict warnings を付ける (§C2.6)。
aiformat_add_library(aiformat_leak_scan_core BOUNDARY
    BASE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/include
    SOURCES
        cli.cpp
    PUBLIC_HEADERS
        ${CMAKE_CURRENT_SOURCE_DIR}/include/aiformat/leak_scan/cli.h
    PUBLIC_LIBS
        aiformat_common   # 公開ヘッダに Expected が現れる
        aiformat_leak     # 公開ヘッダに KeywordConfig が現れる
        aiformat_leak_cli) # 公開ヘッダに Console が現れる

aiformat_add_app(aiformat_leak_scan
    OUTPUT_NAME aiformat-leak-scan
    SOURCES
        main.cpp
    LIBS
        aiformat_leak_scan_core)
