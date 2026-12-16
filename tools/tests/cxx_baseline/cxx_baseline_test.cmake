# cpp/LudiarsCxxBaseline.cmake のテスト。baseline を include した小さな CMake プロジェクトを configure し、
# compile_commands.json で警告・エラー化・hardening のフラグが意図した TU にだけ付くことを確かめる。
# Node 版 (cpp/LudiarsCxxBaseline.test.mjs) の 4 ケースを、cmake だけで動くスクリプトへ移したもの。
#
# 単独で動かす (全ケースを、入っているコンパイラ全部で):
#   cmake -P tools/tests/cxx_baseline/cxx_baseline_test.cmake
# 絞って動かす (CTest はこの形で 1 ケースずつ呼ぶ。tools/tests/cxx_baseline/CMakeLists.txt):
#   cmake -DCASE=hardening -DC_COMPILER=clang -DCXX_COMPILER=clang++ -P tools/tests/cxx_baseline/cxx_baseline_test.cmake
#
# 引数 (どれも省略できる):
#   CASE          warnings / hardening / partial_hardening / removed_function。省略で 4 つ全部
#   C_COMPILER    C コンパイラ。CXX_COMPILER と組で渡す。省略で gcc/g++ と clang/clang++ のうち入っている組
#   CXX_COMPILER  C++ コンパイラ
#   BASELINE      検査する baseline。省略でこのリポの cpp/LudiarsCxxBaseline.cmake
#   WORK_DIR      作業ディレクトリ (中身は消してから使い、終わったら消す)。省略で一時ディレクトリ
#
# 終了コード: 全部通れば 0、1 つでも外れれば 1。コンパイラが無いときは "cxx_baseline: skip" を出して 0
# (CTest はこの文言を SKIP_REGULAR_EXPRESSION で拾い、Skipped と表示する)。
cmake_minimum_required(VERSION 3.24)

set(baseline_all_cases warnings hardening partial_hardening removed_function)
set(baseline_source_names core legacy app vendor)
set_property(GLOBAL PROPERTY CXX_BASELINE_FAILURES 0)

# 期待が外れたことを記録する。最後にまとめて失敗にするので、1 回の実行で外れた項目が全部見える。
function(baseline_fail text)
    get_property(count GLOBAL PROPERTY CXX_BASELINE_FAILURES)
    math(EXPR count "${count} + 1")
    set_property(GLOBAL PROPERTY CXX_BASELINE_FAILURES "${count}")
    message(NOTICE "    NG: ${text}")
endfunction()

# `<program> --version` が終了コード 0 で動くか。
function(baseline_program_works out_var program)
    execute_process(COMMAND "${program}" --version RESULT_VARIABLE result OUTPUT_QUIET ERROR_QUIET)
    if(result STREQUAL "0")
        set(${out_var} TRUE PARENT_SCOPE)
    else()
        set(${out_var} FALSE PARENT_SCOPE)
    endif()
endfunction()

# コンパイル引数 (前後に空白を足した 1 行。変数名で受け取る) に、独立した引数として flag が現れる回数。
# 隣り合う引数は区切りの空白を共有するので、見つけた位置の末尾の空白から探し直す。
function(baseline_count out_var command_var flag)
    set(rest "${${command_var}}")
    set(needle " ${flag} ")
    string(LENGTH "${needle}" needle_length)
    set(count 0)
    while(TRUE)
        string(FIND "${rest}" "${needle}" position)
        if(position EQUAL -1)
            break()
        endif()
        math(EXPR count "${count} + 1")
        math(EXPR next "${position} + ${needle_length} - 1")
        string(SUBSTRING "${rest}" ${next} -1 rest)
    endwhile()
    set(${out_var} ${count} PARENT_SCOPE)
endfunction()

# <prefix>_command_<name> に flag が付いていること (present が TRUE) / 付いていないこと (FALSE) を確かめる。
function(baseline_expect_flag prefix name flag present text)
    baseline_count(count ${prefix}_command_${name} "${flag}")
    if(present AND count EQUAL 0)
        baseline_fail("${text} (${name} に ${flag} が無い)")
    elseif(NOT present AND NOT count EQUAL 0)
        baseline_fail("${text} (${name} に ${flag} がある)")
    endif()
endfunction()

# demo_core (準拠 target) / demo_legacy (準拠前) / host_app (demo_core を使うホスト。warnings はリンクしない) /
# vendor (third_party。baseline の target を何もリンクしない) の 4 つを持つプロジェクトを書く。
# pre は baseline の include より前に、extra は最後に書く。
function(baseline_write_project directory pre extra)
    file(MAKE_DIRECTORY "${directory}/third_party")
    foreach(name IN ITEMS core legacy app third_party/vendor)
        file(WRITE "${directory}/${name}.cpp" "int f() { return 0; }\n")
    endforeach()
    file(WRITE "${directory}/third_party/CMakeLists.txt" "add_library(vendor STATIC vendor.cpp)\n")
    string(JOIN "\n" text
        "cmake_minimum_required(VERSION 3.24)"
        "project(demo LANGUAGES C CXX)"
        "${pre}"
        "include(\"${baseline_file}\")"
        "add_subdirectory(third_party)"
        "add_library(demo_core STATIC core.cpp)"
        "target_link_libraries(demo_core PUBLIC ludiars_cxx_usage PRIVATE ludiars_cxx_warnings)"
        "ludiars_cxx_mark_warnings_compliant(demo_core)"
        "add_library(demo_legacy STATIC legacy.cpp)"
        "target_link_libraries(demo_legacy PUBLIC ludiars_cxx_usage PRIVATE ludiars_cxx_warnings)"
        "add_executable(host_app app.cpp)"
        "target_link_libraries(host_app PRIVATE demo_core)"
        "${extra}"
        "")
    file(WRITE "${directory}/CMakeLists.txt" "${text}")
endfunction()

# baseline_configure(<prefix> [OPTIONS <NAME=VALUE>...] [PRE <cmake コード>] [EXTRA <cmake コード>])
#   プロジェクトを書いて configure する。呼び出し側に次を返す:
#     <prefix>_ok              configure が通り、compile_commands.json を読めたか
#     <prefix>_output          configure の stdout と stderr
#     <prefix>_command_<name>  ソース <name>.cpp のコンパイル引数 1 行 (前後に空白を足してある)
function(baseline_configure prefix)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "PRE;EXTRA" "OPTIONS")
    if(arg_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "baseline_configure: 不明な引数 ${arg_UNPARSED_ARGUMENTS}")
    endif()

    set(directory "${baseline_work_dir}/project")
    file(REMOVE_RECURSE "${directory}")
    baseline_write_project("${directory}" "${arg_PRE}" "${arg_EXTRA}")

    set(definitions "")
    foreach(option IN LISTS arg_OPTIONS)
        list(APPEND definitions "-D${option}")
    endforeach()
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -S "${directory}" -B "${directory}/build" -G "${baseline_generator}"
                "-DCMAKE_C_COMPILER=${baseline_c_compiler}" "-DCMAKE_CXX_COMPILER=${baseline_cxx_compiler}"
                -DCMAKE_EXPORT_COMPILE_COMMANDS=ON ${definitions}
        RESULT_VARIABLE result
        OUTPUT_VARIABLE standard_output
        ERROR_VARIABLE standard_error)
    set(${prefix}_output "${standard_output}\n${standard_error}" PARENT_SCOPE)
    set(${prefix}_ok FALSE PARENT_SCOPE)
    if(NOT result STREQUAL "0")
        file(REMOVE_RECURSE "${directory}")
        return()
    endif()

    file(READ "${directory}/build/compile_commands.json" json)
    file(REMOVE_RECURSE "${directory}")
    string(JSON entry_count LENGTH "${json}")
    set(index 0)
    while(index LESS entry_count)
        string(JSON file_path GET "${json}" ${index} file)
        # CMake の generator は "command" (1 行の文字列) で書く。"arguments" (配列) の形は扱わない。
        string(JSON command GET "${json}" ${index} command)
        cmake_path(GET file_path STEM LAST_ONLY name)
        set(${prefix}_command_${name} " ${command} " PARENT_SCOPE)
        math(EXPR index "${index} + 1")
    endwhile()
    set(${prefix}_ok TRUE PARENT_SCOPE)
endfunction()

# configure が通り、4 つのソースすべてのコンパイル引数を読めたことを確かめる。読めたら out_var が TRUE。
macro(baseline_require_commands out_var prefix)
    set(${out_var} TRUE)
    if(NOT ${prefix}_ok)
        baseline_fail("configure が失敗した:\n${${prefix}_output}")
        set(${out_var} FALSE)
    else()
        foreach(baseline_required_name IN LISTS baseline_source_names)
            if(NOT DEFINED ${prefix}_command_${baseline_required_name})
                baseline_fail("compile_commands.json に ${baseline_required_name}.cpp が無い")
                set(${out_var} FALSE)
            endif()
        endforeach()
    endif()
endmacro()

# 警告は Praesidium の警告パスを含み、非推奨のエラー化は準拠 target だけ (§C4.3)。
function(baseline_case_warnings)
    baseline_configure(on OPTIONS LUDIARS_CXX_WARNINGS_AS_ERRORS=ON)
    baseline_require_commands(readable on)
    if(NOT readable)
        return()
    endif()
    foreach(flag IN ITEMS -Wall -Wextra -Wformat=2 -Wvla -Wnull-dereference)
        foreach(name IN ITEMS core legacy)
            baseline_expect_flag(on ${name} ${flag} TRUE "${flag} が warnings をリンクした target に付く")
        endforeach()
        foreach(name IN ITEMS app vendor)
            baseline_expect_flag(on ${name} ${flag} FALSE "${flag} は warnings をリンクしない target に漏れない")
        endforeach()
    endforeach()
    foreach(flag IN ITEMS -Werror -Werror=deprecated-declarations)
        baseline_expect_flag(on core ${flag} TRUE "準拠 target は全警告と非推奨をエラー化")
    endforeach()
    baseline_expect_flag(on legacy -Werror=return-type TRUE "準拠前の target にも段 1 のエラー化は付く")
    foreach(flag IN ITEMS -Werror -Werror=deprecated-declarations)
        baseline_expect_flag(on legacy ${flag} FALSE "準拠前の target は非推奨をエラーにしない")
    endforeach()
endfunction()

# LUDIARS_CXX_HARDENING はビルド全体に同じ値で付く (§C2.9 / §C4.10)。
function(baseline_case_hardening)
    baseline_configure(on OPTIONS LUDIARS_CXX_HARDENING=ON)
    baseline_require_commands(readable on)
    if(readable)
        foreach(name IN LISTS baseline_source_names)
            foreach(flag IN ITEMS -D_GLIBCXX_ASSERTIONS -D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_EXTENSIVE
                                  -ftrivial-auto-var-init=pattern)
                baseline_expect_flag(on ${name} ${flag} TRUE "LUDIARS_CXX_HARDENING=ON は全 TU に付く")
            endforeach()
        endforeach()
    endif()

    baseline_configure(off OPTIONS LUDIARS_CXX_HARDENING=OFF)
    baseline_require_commands(readable off)
    if(readable)
        foreach(name IN LISTS baseline_source_names)
            string(FIND "${off_command_${name}}" "_GLIBCXX_ASSERTIONS" position)
            if(NOT position EQUAL -1)
                baseline_fail("LUDIARS_CXX_HARDENING=OFF なのに ${name} に _GLIBCXX_ASSERTIONS がある")
            endif()
        endforeach()
    endif()
endfunction()

# ディレクトリに hardening のマクロが一部あっても、残りの項目は付く (§C2.9 / §C4.10)。
# ホストが include より前に _GLIBCXX_ASSERTIONS だけを付けていても、libc++ / MSVC STL のマクロと
# pattern 初期化を、usage をリンクしない vendor にも付ける (付いた項目は重ねない)。
function(baseline_case_partial_hardening)
    foreach(pre IN ITEMS "add_compile_definitions(_GLIBCXX_ASSERTIONS)" "add_definitions(-D_GLIBCXX_ASSERTIONS)")
        baseline_configure(on OPTIONS LUDIARS_CXX_HARDENING=ON PRE "${pre}")
        baseline_require_commands(readable on)
        if(NOT readable)
            continue()
        endif()
        foreach(name IN ITEMS core vendor)
            foreach(flag IN ITEMS -D_GLIBCXX_ASSERTIONS -D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_EXTENSIVE
                                  -D_MSVC_STL_HARDENING=1 -ftrivial-auto-var-init=pattern)
                baseline_count(count on_command_${name} "${flag}")
                if(NOT count EQUAL 1)
                    baseline_fail("${pre}: ${name} に ${flag} が 1 回だけ付く (実際は ${count} 回)")
                endif()
            endforeach()
        endforeach()
    endforeach()
endfunction()

# target ごとの ludiars_cxx_enable_hardening は廃止 (configure で止まる)。
function(baseline_case_removed_function)
    baseline_configure(removed EXTRA "ludiars_cxx_enable_hardening(demo_core)")
    if(removed_ok)
        baseline_fail("configure が通った")
    elseif(NOT removed_output MATCHES "ludiars_cxx_enable_hardening は 2\\.0\\.0[ \t\r\n]+で廃止")
        # message(FATAL_ERROR) は長い行を折り返すので、空白の位置は固定しない。
        baseline_fail("廃止を伝える文言が出ていない:\n${removed_output}")
    endif()
endfunction()

# ---- ここから実行 ----

if(NOT DEFINED BASELINE)
    set(BASELINE "${CMAKE_CURRENT_LIST_DIR}/../../../cpp/LudiarsCxxBaseline.cmake")
endif()
cmake_path(ABSOLUTE_PATH BASELINE NORMALIZE OUTPUT_VARIABLE baseline_file)
if(NOT EXISTS "${baseline_file}" OR IS_DIRECTORY "${baseline_file}")
    message(FATAL_ERROR "cxx_baseline: baseline が無い: ${baseline_file}")
endif()

if(DEFINED CASE)
    if(NOT CASE IN_LIST baseline_all_cases)
        string(JOIN " / " baseline_case_names ${baseline_all_cases})
        message(FATAL_ERROR "cxx_baseline: 不明な CASE: ${CASE} (${baseline_case_names} のどれか)")
    endif()
    set(baseline_cases "${CASE}")
else()
    set(baseline_cases ${baseline_all_cases})
endif()

# コンパイラの組は "C|C++" の形で持つ。
if(DEFINED C_COMPILER AND DEFINED CXX_COMPILER)
    set(baseline_candidates "${C_COMPILER}|${CXX_COMPILER}")
elseif(DEFINED C_COMPILER OR DEFINED CXX_COMPILER)
    message(FATAL_ERROR "cxx_baseline: C_COMPILER と CXX_COMPILER は組で渡す")
else()
    set(baseline_candidates "gcc|g++" "clang|clang++")
endif()
set(baseline_pairs "")
foreach(pair IN LISTS baseline_candidates)
    string(REPLACE "|" ";" tools "${pair}")
    list(GET tools 0 c_compiler)
    list(GET tools 1 cxx_compiler)
    baseline_program_works(c_works "${c_compiler}")
    baseline_program_works(cxx_works "${cxx_compiler}")
    if(c_works AND cxx_works)
        list(APPEND baseline_pairs "${pair}")
    endif()
endforeach()
if(NOT baseline_pairs)
    message(NOTICE "cxx_baseline: skip (コンパイラが無い: ${baseline_candidates})")
    return()
endif()

baseline_program_works(baseline_has_ninja ninja)
if(baseline_has_ninja)
    set(baseline_generator "Ninja")
else()
    set(baseline_generator "Unix Makefiles")
endif()

if(DEFINED WORK_DIR)
    cmake_path(ABSOLUTE_PATH WORK_DIR NORMALIZE OUTPUT_VARIABLE baseline_work_dir)
else()
    set(baseline_temp_root "$ENV{TMPDIR}")
    if(baseline_temp_root STREQUAL "")
        set(baseline_temp_root "$ENV{TEMP}")
    endif()
    if(baseline_temp_root STREQUAL "")
        set(baseline_temp_root "/tmp")
    endif()
    file(TO_CMAKE_PATH "${baseline_temp_root}" baseline_temp_root)
    string(RANDOM LENGTH 12 baseline_suffix)
    set(baseline_work_dir "${baseline_temp_root}/ludiars-baseline-${baseline_suffix}")
endif()
file(REMOVE_RECURSE "${baseline_work_dir}")
file(MAKE_DIRECTORY "${baseline_work_dir}")

foreach(pair IN LISTS baseline_pairs)
    string(REPLACE "|" ";" tools "${pair}")
    list(GET tools 0 baseline_c_compiler)
    list(GET tools 1 baseline_cxx_compiler)
    foreach(case IN LISTS baseline_cases)
        get_property(failures_before GLOBAL PROPERTY CXX_BASELINE_FAILURES)
        message(NOTICE "cxx_baseline: ${baseline_cxx_compiler}: ${case}")
        cmake_language(CALL "baseline_case_${case}")
        get_property(failures_after GLOBAL PROPERTY CXX_BASELINE_FAILURES)
        if(failures_after EQUAL failures_before)
            message(NOTICE "    ok")
        endif()
    endforeach()
endforeach()
file(REMOVE_RECURSE "${baseline_work_dir}")

get_property(baseline_failures GLOBAL PROPERTY CXX_BASELINE_FAILURES)
if(NOT baseline_failures EQUAL 0)
    message(FATAL_ERROR "cxx_baseline: ${baseline_failures} 件の期待が外れた")
endif()
