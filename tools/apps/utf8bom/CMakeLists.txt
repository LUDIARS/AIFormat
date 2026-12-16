# aiformat-utf8bom。このアプリの担当は、このディレクトリと tests/apps_utf8bom/ の中だけを編集する。

# 処理の本体。テスト (tests/apps_utf8bom/) からも呼べるように、main と分けてライブラリにする。
# ファイルの中身 (外部由来のバイト列) を読むので、境界層として strict warnings を付ける (§C2.6)。
aiformat_add_library(aiformat_utf8bom_core BOUNDARY
    SOURCES
        utf8bom.cpp
    PUBLIC_HEADERS
        ${CMAKE_CURRENT_SOURCE_DIR}/include/aiformat/utf8bom/utf8bom.h
    BASE_DIR
        ${CMAKE_CURRENT_SOURCE_DIR}/include
    PUBLIC_LIBS
        aiformat_common) # 公開ヘッダに common の Expected が現れる

aiformat_add_app(aiformat_utf8bom
    OUTPUT_NAME aiformat-utf8bom
    SOURCES
        main.cpp
    LIBS
        aiformat_common
        aiformat_utf8bom_core)
