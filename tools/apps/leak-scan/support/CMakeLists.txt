# aiformat_leak_cli: leak checker の 3 つのアプリが共有する CLI の補助 (標準出力への書き込み口と、Node の path に当たるパスの操作)。
# アプリの担当が編集できるのは apps/ の中だけなので、ここに置いている。aiformat_common へ移す候補。

# OS 依存の実装はソースファイルで分け、ここで選ぶ (§C4.9)。対応しない OS では configure で止める。
if(WIN32)
    set(_aiformat_leak_cli_platform_sources platform_win.cpp)
elseif(UNIX)
    set(_aiformat_leak_cli_platform_sources platform_posix.cpp)
else()
    message(FATAL_ERROR "aiformat_leak_cli: このプラットフォームには対応していない (Windows / POSIX だけ)")
endif()

aiformat_add_library(aiformat_leak_cli BOUNDARY
    BASE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/include
    SOURCES
        console.cpp
        paths.cpp
        ${_aiformat_leak_cli_platform_sources}
    PUBLIC_HEADERS
        ${CMAKE_CURRENT_SOURCE_DIR}/include/aiformat/leak_cli/console.h
        ${CMAKE_CURRENT_SOURCE_DIR}/include/aiformat/leak_cli/paths.h
    PUBLIC_LIBS
        aiformat_common) # 公開ヘッダに common の Expected が現れる
