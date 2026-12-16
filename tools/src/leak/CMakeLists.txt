# aiformat_leak: 流出検査 (leak checker) のライブラリ。scripts/leak-checker/ の移植。
# 語ファイル・走査するファイル・git / gh の出力 (外部由来のバイト列) を読むので、境界層として strict warnings を付ける (§C2.6)。
aiformat_add_library(aiformat_leak BOUNDARY
    SOURCES
        category_policy.cpp
        error.cpp
        git_history.cpp
        github_repositories.cpp
        history_audit.cpp
        host_identifiers.cpp
        keyword_config.cpp
        leak_exclusions.cpp
        path_filter.cpp
        report_json.cpp
        scanner.cpp
        text_match.cpp
    PUBLIC_HEADERS
        ${PROJECT_SOURCE_DIR}/include/aiformat/leak/category_policy.h
        ${PROJECT_SOURCE_DIR}/include/aiformat/leak/error.h
        ${PROJECT_SOURCE_DIR}/include/aiformat/leak/git_history.h
        ${PROJECT_SOURCE_DIR}/include/aiformat/leak/github_repositories.h
        ${PROJECT_SOURCE_DIR}/include/aiformat/leak/history_audit.h
        ${PROJECT_SOURCE_DIR}/include/aiformat/leak/host_identifiers.h
        ${PROJECT_SOURCE_DIR}/include/aiformat/leak/keyword_config.h
        ${PROJECT_SOURCE_DIR}/include/aiformat/leak/leak_exclusions.h
        ${PROJECT_SOURCE_DIR}/include/aiformat/leak/report_json.h
        ${PROJECT_SOURCE_DIR}/include/aiformat/leak/scanner.h
    PUBLIC_LIBS
        aiformat_common) # 公開ヘッダに common の Expected・Json が現れる
