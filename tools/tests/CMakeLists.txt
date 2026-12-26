# テストの登録。1 モジュール 1 ディレクトリで、各ディレクトリの CMakeLists.txt が aiformat_add_test を呼ぶ (§C3.2)。
# テストを足すときは、自分のモジュールのディレクトリの中だけを編集する (このファイルは触らない)。

# テストが共有する補助 (一時ディレクトリなど)。ヘッダだけのライブラリ。
add_library(aiformat_test_support INTERFACE)
target_sources(aiformat_test_support INTERFACE
    FILE_SET HEADERS BASE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/support"
    FILES "${CMAKE_CURRENT_SOURCE_DIR}/support/aiformat/testing/temp_directory.h")
target_link_libraries(aiformat_test_support INTERFACE ludiars_cxx_usage aiformat_common)
# ヘッダだけの INTERFACE ライブラリには警告を付けるソースが無い。使う側のテストの警告設定で検査される。
ludiars_cxx_mark_warnings_compliant(aiformat_test_support)

add_subdirectory(common)
add_subdirectory(leak)
add_subdirectory(stub)

# アプリのテスト。各アプリの担当が自分のディレクトリにテストを足す。
add_subdirectory(apps_leak_scan)
add_subdirectory(apps_public_leak_audit)
add_subdirectory(apps_public_history_audit)
add_subdirectory(apps_repo_status)
add_subdirectory(apps_stub_scan)
add_subdirectory(apps_utf8bom)
add_subdirectory(cxx_baseline)
