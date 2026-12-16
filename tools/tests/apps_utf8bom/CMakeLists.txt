# aiformat-utf8bom のテスト。このアプリの担当が、このディレクトリの中にテストを足す。

# 本体 (apps/utf8bom/utf8bom.cpp) を直接呼ぶテスト。
aiformat_add_test(apps_utf8bom
    MODULE apps_utf8bom
    SOURCES test_utf8bom.cpp
    LIBS aiformat_common aiformat_utf8bom_core)

# 実行ファイルを起動して確かめるテスト。パスを DEFINITIONS で渡し、aiformat::common::run_process で起動する。
aiformat_add_test(apps_utf8bom_cli
    MODULE apps_utf8bom
    SOURCES test_utf8bom_cli.cpp
    LIBS aiformat_common
    DEFINITIONS "AIFORMAT_APPS_TEST_EXECUTABLE=\"$<TARGET_FILE:aiformat_utf8bom>\"")
# テストが起動する実行ファイルを、テストより先にビルドする。
add_dependencies(aiformat_test_apps_utf8bom_cli aiformat_utf8bom)
