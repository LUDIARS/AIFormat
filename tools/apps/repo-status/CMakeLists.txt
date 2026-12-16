# aiformat-repo-status。このアプリの担当は、このディレクトリと tests/apps_repo_status/ の中だけを編集する。

# 処理の本体。テスト (tests/apps_repo_status/) からも呼べるように、main と分けてライブラリにする。
# git の出力 (外部由来のバイト列) を読むので、境界層として strict warnings を付ける (§C2.6)。
aiformat_add_library(aiformat_repo_status_core BOUNDARY
    SOURCES
        repo_status.cpp
    PUBLIC_HEADERS
        ${CMAKE_CURRENT_SOURCE_DIR}/include/aiformat/repo_status/repo_status.h
    BASE_DIR
        ${CMAKE_CURRENT_SOURCE_DIR}/include
    PUBLIC_LIBS
        aiformat_common) # 公開ヘッダに common の Expected が現れる

aiformat_add_app(aiformat_repo_status
    OUTPUT_NAME aiformat-repo-status
    SOURCES
        main.cpp
    LIBS
        aiformat_common
        aiformat_repo_status_core)
