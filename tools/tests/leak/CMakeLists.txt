# aiformat_leak のテスト。移行元の scripts/leak-checker/*.test.mjs を 1 ファイルずつ移している。
# 各 TEST の上のコメントに、元の Node のテスト名を書いてある。
aiformat_add_test(leak_host_identifiers MODULE leak SOURCES test_host_identifiers.cpp LIBS aiformat_leak)
aiformat_add_test(leak_keyword_config MODULE leak SOURCES test_keyword_config.cpp LIBS aiformat_leak)
aiformat_add_test(leak_exclusions MODULE leak SOURCES test_leak_exclusions.cpp LIBS aiformat_leak)
aiformat_add_test(leak_category_policy MODULE leak SOURCES test_category_policy.cpp LIBS aiformat_leak)
aiformat_add_test(leak_scanner MODULE leak SOURCES test_scanner.cpp LIBS aiformat_leak)
aiformat_add_test(leak_git_history MODULE leak SOURCES test_git_history.cpp LIBS aiformat_leak)
aiformat_add_test(leak_github_repositories MODULE leak SOURCES test_github_repositories.cpp LIBS aiformat_leak)
aiformat_add_test(leak_history_audit MODULE leak SOURCES test_history_audit.cpp LIBS aiformat_leak)
