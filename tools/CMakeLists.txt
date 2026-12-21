# AIFormat の C++ ツール (leak checker とワークスペース補助)。
# 規約: ../cpp/RULE_CODE_CPP.md。使い方: README.md。
cmake_minimum_required(VERSION 3.24) # §C3.6 (FILE_SET HEADERS / VERIFY_INTERFACE_HEADER_SETS)
project(aiformat_tools VERSION 0.1.0 LANGUAGES CXX)

# §C4.2: baseline は project() の直後、target の定義より前に include する。
# tools/ は AIFormat 自身のコードなので、同期コピーを作らず正本を直接読む。
include("${CMAKE_CURRENT_SOURCE_DIR}/../cpp/LudiarsCxxBaseline.cmake")

option(AIFORMAT_BUILD_TESTS "aiformat のテスト (GoogleTest) をビルドする" ON)

# 依存はホストに入れたパッケージだけを使う (§C4.8)。FetchContent とソースの同梱はしない。
find_package(nlohmann_json 3.11 REQUIRED)
find_package(OpenSSL 3.0 REQUIRED COMPONENTS Crypto)

include(cmake/AiformatTargets.cmake)

add_subdirectory(src/common)
add_subdirectory(src/leak)
add_subdirectory(src/stub)

# アプリは 1 ディレクトリ 1 実行ファイル。各担当は自分のディレクトリの中だけを編集する。
add_subdirectory(apps/leak-scan)
add_subdirectory(apps/public-leak-audit)
add_subdirectory(apps/public-history-audit)
add_subdirectory(apps/repo-status)
add_subdirectory(apps/stub-scan)
add_subdirectory(apps/utf8bom)

if(AIFORMAT_BUILD_TESTS)
    # §C3.3: テストを作ると決めたのに GoogleTest が無ければ configure で止める (REQUIRED)。
    # NOLINTNEXTLINE(cpp-rules-C3.1): AIFormat は Ergo を取り込まないので mini-gtest を使えない。ホストに入れた GoogleTest 1 つに固定する (§C3.1)
    find_package(GTest 1.12 REQUIRED)
    include(GoogleTest)
    enable_testing()
    add_subdirectory(testing/process_probe)
    add_subdirectory(tests)
endif()

# §C4.1 / §C4.2 / §C4.4 / §C4.7: aiformat_ で始まる全 target を configure の最後に検査する。
ludiars_cxx_check_targets(PREFIX aiformat_ MODE FATAL_ERROR)
