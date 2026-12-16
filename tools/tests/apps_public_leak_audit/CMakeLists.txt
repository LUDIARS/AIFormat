# aiformat-public-leak-audit のテスト。このアプリの担当が、このディレクトリの中にテストを足す。
#
# 一時ディレクトリの git リポジトリと偽の gh は、tests/apps_leak_scan/ の
# aiformat_leak_app_test_support (ヘッダだけのライブラリ) を使う。実際の GitHub へは接続しない。

# 移行元の scripts/github-public-leak-audit.test.mjs と 1 対 1 のテスト。
aiformat_add_test(apps_public_leak_audit_github_public_leak_audit
    MODULE apps_public_leak_audit
    SOURCES test_github_public_leak_audit.cpp
    LIBS aiformat_public_leak_audit_core aiformat_leak_app_test_support)

# 引数の解釈。
aiformat_add_test(apps_public_leak_audit_options
    MODULE apps_public_leak_audit
    SOURCES test_options.cpp
    LIBS aiformat_public_leak_audit_core aiformat_leak_app_test_support)

# 監査の全体を、偽の gh と一時ディレクトリの git リポジトリで確かめる (プロセスは起動しない)。
aiformat_add_test(apps_public_leak_audit_run_audit
    MODULE apps_public_leak_audit
    SOURCES test_run_audit.cpp
    LIBS aiformat_public_leak_audit_core aiformat_leak_app_test_support)

# 実行ファイルを起動するテスト (gh を呼ばない引数だけ)。
aiformat_add_test(apps_public_leak_audit_program
    MODULE apps_public_leak_audit
    SOURCES test_program.cpp
    LIBS aiformat_leak_app_test_support
    DEFINITIONS "AIFORMAT_APPS_TEST_EXECUTABLE=\"$<TARGET_FILE:aiformat_public_leak_audit>\"")
# テストが起動する実行ファイルを、テストより先にビルドする。
add_dependencies(aiformat_test_apps_public_leak_audit_program aiformat_public_leak_audit)
