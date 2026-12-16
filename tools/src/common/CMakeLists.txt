# aiformat_common: エラー型と Expected、UTF-8 の文字列処理、ファイルの読み書き、外部プロセスの実行、引数の補助。
# 設定ファイルと git / gh の出力 (外部由来のバイト列) を読むので、境界層として strict warnings を付ける (§C2.6)。

# OS 依存の実装はソースファイルで分け、ここで選ぶ (§C4.9)。対応しない OS では configure で止める。
if(WIN32)
    set(_aiformat_common_platform_sources arguments_win.cpp environment_win.cpp process_win.cpp)
    set(_aiformat_common_platform_libs shell32) # CommandLineToArgvW
elseif(UNIX)
    set(_aiformat_common_platform_sources arguments_posix.cpp environment_posix.cpp process_posix.cpp)
    set(_aiformat_common_platform_libs "")
else()
    message(FATAL_ERROR "aiformat_common: このプラットフォームには対応していない (Windows / POSIX だけ)")
endif()

aiformat_add_library(aiformat_common BOUNDARY
    SOURCES
        arguments.cpp
        atomic_write_file.cpp
        error.cpp
        file_io.cpp
        json.cpp
        log.cpp
        path_utf8.cpp
        sha256.cpp
        text.cpp
        unicode_tables.cpp
        ${_aiformat_common_platform_sources}
    PUBLIC_HEADERS
        ${PROJECT_SOURCE_DIR}/include/aiformat/common/arguments.h
        ${PROJECT_SOURCE_DIR}/include/aiformat/common/atomic_write_file.h
        ${PROJECT_SOURCE_DIR}/include/aiformat/common/boundary.h
        ${PROJECT_SOURCE_DIR}/include/aiformat/common/concepts.h
        ${PROJECT_SOURCE_DIR}/include/aiformat/common/environment.h
        ${PROJECT_SOURCE_DIR}/include/aiformat/common/error.h
        ${PROJECT_SOURCE_DIR}/include/aiformat/common/expected.h
        ${PROJECT_SOURCE_DIR}/include/aiformat/common/file_io.h
        ${PROJECT_SOURCE_DIR}/include/aiformat/common/json.h
        ${PROJECT_SOURCE_DIR}/include/aiformat/common/macros.h
        ${PROJECT_SOURCE_DIR}/include/aiformat/common/narrow.h
        ${PROJECT_SOURCE_DIR}/include/aiformat/common/path_utf8.h
        ${PROJECT_SOURCE_DIR}/include/aiformat/common/process.h
        ${PROJECT_SOURCE_DIR}/include/aiformat/common/sha256.h
        ${PROJECT_SOURCE_DIR}/include/aiformat/common/text.h
    PUBLIC_LIBS
        nlohmann_json::nlohmann_json # json.h の Json 型
    PRIVATE_LIBS
        OpenSSL::Crypto
        ${_aiformat_common_platform_libs})
