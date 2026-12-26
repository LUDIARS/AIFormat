aiformat_add_library(aiformat_stub BOUNDARY
    SOURCES scanner.cpp marker.cpp
    PUBLIC_HEADERS ${PROJECT_SOURCE_DIR}/include/aiformat/stub/scanner.h
    PUBLIC_LIBS aiformat_common)
