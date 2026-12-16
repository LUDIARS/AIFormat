# aiformat_common のテスト。1 ファイル 1 実行ファイルにして、失敗したときにどの単位かが分かるようにする。
aiformat_add_test(common_expected MODULE common SOURCES test_expected.cpp LIBS aiformat_common)
aiformat_add_test(common_concepts MODULE common SOURCES test_common_concepts.cpp LIBS aiformat_common)
aiformat_add_test(common_text MODULE common SOURCES test_text.cpp LIBS aiformat_common)
aiformat_add_test(common_sha256 MODULE common SOURCES test_sha256.cpp LIBS aiformat_common)
aiformat_add_test(common_json MODULE common SOURCES test_json.cpp LIBS aiformat_common)
aiformat_add_test(common_file_io MODULE common SOURCES test_file_io.cpp LIBS aiformat_common)
aiformat_add_test(common_arguments MODULE common SOURCES test_arguments.cpp LIBS aiformat_common)
aiformat_add_test(common_process
    MODULE common
    SOURCES test_process.cpp
    LIBS aiformat_common
    DEFINITIONS "AIFORMAT_COMMON_TEST_PROCESS_PROBE=\"$<TARGET_FILE:aiformat_process_probe>\"")
# テストが起動する実行ファイルを、テストより先にビルドする。
add_dependencies(aiformat_test_common_process aiformat_process_probe)
