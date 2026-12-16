# aiformat の target を作る共通関数。baseline のリンク・警告の準拠宣言・テスト登録をここにまとめ、
# 各ディレクトリの CMakeLists.txt には target ごとの違い (ソースと依存) だけを書く (§C3.2 / §C4.2 / §C4.3)。

# 内部: 自リポの target が必ず持つ設定 (§C4.2 の 2 つの baseline、§C4.3 の準拠 target 一覧)。
function(_aiformat_apply_baseline target)
    target_link_libraries(${target} PUBLIC ludiars_cxx_usage PRIVATE ludiars_cxx_warnings)
    ludiars_cxx_mark_warnings_compliant(${target})
endfunction()

# aiformat_add_library(<target>
#     SOURCES <file>...            実装 (.cpp)。OS 依存のソースは呼び出し側で選んで渡す (§C4.9)
#     PUBLIC_HEADERS <file>...     公開ヘッダ。BASE_DIR からの相対で include される (§C3.6 の FILE_SET)
#     [BASE_DIR <dir>]             公開ヘッダの基準ディレクトリ (既定: tools/include)
#     [PUBLIC_LIBS <target>...]    公開ヘッダに型が現れる依存だけ (§C4.5)
#     [PRIVATE_LIBS <target>...]
#     [BOUNDARY])                  外部由来のバイト列を読む境界層 (§C2.6 / §C2.7 の strict warnings と sanitizer)
function(aiformat_add_library target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "BOUNDARY" "BASE_DIR" "SOURCES;PUBLIC_HEADERS;PUBLIC_LIBS;PRIVATE_LIBS")
    if(arg_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "aiformat_add_library(${target}): 不明な引数 ${arg_UNPARSED_ARGUMENTS}")
    endif()
    if(NOT arg_SOURCES)
        message(FATAL_ERROR "aiformat_add_library(${target}): SOURCES が必要")
    endif()
    if(NOT arg_BASE_DIR)
        set(arg_BASE_DIR "${PROJECT_SOURCE_DIR}/include")
    endif()

    add_library(${target} STATIC)
    target_sources(${target} PRIVATE ${arg_SOURCES})
    if(arg_PUBLIC_HEADERS)
        target_sources(${target} PUBLIC FILE_SET HEADERS BASE_DIRS "${arg_BASE_DIR}" FILES ${arg_PUBLIC_HEADERS})
    endif()
    _aiformat_apply_baseline(${target})
    target_link_libraries(${target} PUBLIC ${arg_PUBLIC_LIBS} PRIVATE ${arg_PRIVATE_LIBS})
    if(arg_BOUNDARY)
        ludiars_cxx_enable_strict_warnings(${target})
        if(NOT LUDIARS_CXX_SANITIZE STREQUAL "OFF" AND CMAKE_CXX_COMPILER_ID MATCHES "^(Clang|AppleClang)$")
            # clang だけが検査できる。ほかのコンパイラでは未実施 (README の「検証」に書く)。
            ludiars_cxx_enable_sanitizers(${target} UNSIGNED_INTEGER_OVERFLOW IMPLICIT_CONVERSION)
            # 標準ライブラリと依存ライブラリのヘッダが意図して行う符号なしの wraparound を、理由付きの一覧で外す (§C2.7 / §C3.7)。
            set(ignorelist "${PROJECT_SOURCE_DIR}/cmake/sanitizer-ignorelist.txt")
            target_compile_options(${target} PRIVATE "-fsanitize-ignorelist=${ignorelist}")
            set_property(TARGET ${target} APPEND PROPERTY OBJECT_DEPENDS "${ignorelist}")
        endif()
    endif()
endfunction()

# aiformat_add_app(<target>
#     OUTPUT_NAME <name>           実行ファイル名 (例: aiformat-leak-scan)
#     SOURCES <file>...
#     [LIBS <target>...])
function(aiformat_add_app target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "OUTPUT_NAME" "SOURCES;LIBS")
    if(arg_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "aiformat_add_app(${target}): 不明な引数 ${arg_UNPARSED_ARGUMENTS}")
    endif()
    if(NOT arg_OUTPUT_NAME OR NOT arg_SOURCES)
        message(FATAL_ERROR "aiformat_add_app(${target}): OUTPUT_NAME と SOURCES が必要")
    endif()

    add_executable(${target})
    target_sources(${target} PRIVATE ${arg_SOURCES})
    set_target_properties(${target} PROPERTIES OUTPUT_NAME "${arg_OUTPUT_NAME}")
    _aiformat_apply_baseline(${target})
    target_link_libraries(${target} PRIVATE ${arg_LIBS})
endfunction()

# aiformat_add_test(<name>
#     MODULE <module>              tests/<module>/ のモジュール名。CTest の LABELS と、テスト名の接頭辞になる
#     SOURCES <file>...            tests/<module>/test_<unit>.cpp (TEST / TEST_F。独自の main は書かない)
#     [LIBS <target>...]           テスト対象のライブラリ
#     [DEFINITIONS <定義>...])     このテストだけに渡すマクロ (例: 補助の実行ファイルのパス)
# 実行ファイル aiformat_test_<name> を作り、GoogleTest の main をリンクして、TEST 1 件を CTest 1 件として登録する。
function(aiformat_add_test name)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "MODULE" "SOURCES;LIBS;DEFINITIONS")
    if(arg_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "aiformat_add_test(${name}): 不明な引数 ${arg_UNPARSED_ARGUMENTS}")
    endif()
    if(NOT arg_MODULE OR NOT arg_SOURCES)
        message(FATAL_ERROR "aiformat_add_test(${name}): MODULE と SOURCES が必要")
    endif()
    if(NOT AIFORMAT_BUILD_TESTS)
        message(FATAL_ERROR "aiformat_add_test(${name}): AIFORMAT_BUILD_TESTS=OFF のときは呼ばない")
    endif()

    set(target aiformat_test_${name})
    add_executable(${target})
    target_sources(${target} PRIVATE ${arg_SOURCES})
    _aiformat_apply_baseline(${target})
    target_link_libraries(${target} PRIVATE ${arg_LIBS} aiformat_test_support GTest::gtest GTest::gtest_main)
    if(arg_DEFINITIONS)
        target_compile_definitions(${target} PRIVATE ${arg_DEFINITIONS})
    endif()
    gtest_discover_tests(${target}
        TEST_PREFIX "${arg_MODULE}."
        PROPERTIES LABELS "${arg_MODULE}"
        DISCOVERY_TIMEOUT 60)
endfunction()
