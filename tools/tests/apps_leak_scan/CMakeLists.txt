# aiformat-leak-scan のテスト。このアプリの担当が、このディレクトリの中にテストを足す。
#
# 例 (test_arguments.cpp を足すとき):
#   aiformat_add_test(apps_leak_scan_arguments
#       MODULE apps_leak_scan
#       SOURCES test_arguments.cpp
#       LIBS aiformat_common
#       DEFINITIONS "AIFORMAT_APPS_TEST_EXECUTABLE=\"$<TARGET_FILE:aiformat_leak_scan>\"")
# 実行ファイルを起動して確かめるテストは、DEFINITIONS で渡したパスを aiformat::common::run_process に渡す。
# main.cpp の中の処理をテストしたいときは、処理を apps/leak-scan/ の別の .cpp に分け、SOURCES にそのファイルも並べる。

# leak checker の 3 つのアプリのテストが共有する補助 (一時ディレクトリの git リポジトリ、偽の gh)。ヘッダだけのライブラリ。
# apps_public_leak_audit と apps_public_history_audit のテストもリンクする。
add_library(aiformat_leak_app_test_support INTERFACE)
target_sources(aiformat_leak_app_test_support INTERFACE
    FILE_SET HEADERS BASE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/support"
    FILES "${CMAKE_CURRENT_SOURCE_DIR}/support/aiformat/leak_app_testing/fixtures.h")
target_link_libraries(aiformat_leak_app_test_support INTERFACE
    ludiars_cxx_usage aiformat_test_support aiformat_leak aiformat_leak_cli GTest::gtest)
# ヘッダだけの INTERFACE ライブラリには警告を付けるソースが無い。使う側のテストの警告設定で検査される。
ludiars_cxx_mark_warnings_compliant(aiformat_leak_app_test_support)

# 移行元の scripts/env-leak-checker.test.mjs と 1 対 1 のテスト (実行ファイルを起動する)。
aiformat_add_test(apps_leak_scan_env_leak_checker
    MODULE apps_leak_scan
    SOURCES test_env_leak_checker.cpp
    LIBS aiformat_leak_app_test_support
    DEFINITIONS "AIFORMAT_APPS_TEST_EXECUTABLE=\"$<TARGET_FILE:aiformat_leak_scan>\"")
# テストが起動する実行ファイルを、テストより先にビルドする。
add_dependencies(aiformat_test_apps_leak_scan_env_leak_checker aiformat_leak_scan)

# 処理の本体 (aiformat_leak_scan_core) を、プロセスを起動せずに確かめるテスト。
aiformat_add_test(apps_leak_scan_cli
    MODULE apps_leak_scan
    SOURCES test_cli.cpp
    LIBS aiformat_leak_scan_core aiformat_leak_app_test_support)

# 3 つのアプリが共有する CLI の補助 (aiformat_leak_cli) のテスト。
aiformat_add_test(apps_leak_scan_leak_cli
    MODULE apps_leak_scan
    SOURCES test_leak_cli.cpp
    LIBS aiformat_leak_cli aiformat_leak_app_test_support)
