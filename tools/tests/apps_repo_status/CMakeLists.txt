# aiformat-repo-status のテスト。このアプリの担当が、このディレクトリの中にテストを足す。

# テストのプロセスの環境変数を書き換える補助。OS 依存の実装はソースファイルで分け、ここで選ぶ (§C4.9)。
if(WIN32)
    set(_aiformat_repo_status_test_environment test_environment_win.cpp)
elseif(UNIX)
    set(_aiformat_repo_status_test_environment test_environment_posix.cpp)
else()
    message(FATAL_ERROR "tests/apps_repo_status: このプラットフォームには対応していない (Windows / POSIX だけ)")
endif()

# 本体 (apps/repo-status/repo_status.cpp) を直接呼ぶテスト。git のテストは一時ディレクトリにリポジトリを作る。
aiformat_add_test(apps_repo_status
    MODULE apps_repo_status
    SOURCES test_repo_status.cpp ${_aiformat_repo_status_test_environment}
    LIBS aiformat_common aiformat_repo_status_core)

# 実行ファイルを起動して確かめるテスト。パスを DEFINITIONS で渡し、aiformat::common::run_process で起動する。
aiformat_add_test(apps_repo_status_cli
    MODULE apps_repo_status
    SOURCES test_repo_status_cli.cpp ${_aiformat_repo_status_test_environment}
    LIBS aiformat_common
    DEFINITIONS "AIFORMAT_APPS_TEST_EXECUTABLE=\"$<TARGET_FILE:aiformat_repo_status>\"")
# テストが起動する実行ファイルを、テストより先にビルドする。
add_dependencies(aiformat_test_apps_repo_status_cli aiformat_repo_status)
