aiformat_add_library(aiformat_stub_scan_core BOUNDARY
    SOURCES scanner.cpp marker.cpp
    PUBLIC_HEADERS ${CMAKE_CURRENT_SOURCE_DIR}/include/aiformat/stub_scan/scanner.h
    BASE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/include
    PUBLIC_LIBS aiformat_common)

aiformat_add_app(aiformat_stub_scan
    OUTPUT_NAME aiformat-stub-scan
    SOURCES main.cpp
    LIBS aiformat_common aiformat_stub_scan_core)
