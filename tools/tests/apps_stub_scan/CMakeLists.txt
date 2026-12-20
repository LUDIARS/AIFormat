aiformat_add_test(apps_stub_scan
    MODULE apps_stub_scan
    SOURCES test_scanner.cpp test_cli.cpp
    LIBS aiformat_common aiformat_stub_scan_core
    DEFINITIONS "AIFORMAT_APPS_TEST_EXECUTABLE=\"$<TARGET_FILE:aiformat_stub_scan>\"")
add_dependencies(aiformat_test_apps_stub_scan aiformat_stub_scan)
