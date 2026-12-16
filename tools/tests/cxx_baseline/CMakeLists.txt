# cpp/LudiarsCxxBaseline.cmake のテスト。検査の本体は cxx_baseline_test.cmake (`cmake -P` で動くスクリプト) で、
# ここは 1 ケース × 1 コンパイラを 1 つの CTest として登録するだけ。コンパイラが無い組は実行時に Skipped になる。
# 実行: ctest --test-dir <build> -L cxx_baseline
set(aiformat_cxx_baseline_script "${CMAKE_CURRENT_SOURCE_DIR}/cxx_baseline_test.cmake")
set(aiformat_cxx_baseline_file "${PROJECT_SOURCE_DIR}/../cpp/LudiarsCxxBaseline.cmake")

# aiformat_add_cxx_baseline_tests(<名前> <C コンパイラ> <C++ コンパイラ>)
function(aiformat_add_cxx_baseline_tests name c_compiler cxx_compiler)
    foreach(case IN ITEMS warnings hardening partial_hardening removed_function)
        set(test_name "cxx_baseline.${name}.${case}")
        add_test(NAME ${test_name}
            COMMAND "${CMAKE_COMMAND}"
                "-DCASE=${case}"
                "-DC_COMPILER=${c_compiler}"
                "-DCXX_COMPILER=${cxx_compiler}"
                "-DBASELINE=${aiformat_cxx_baseline_file}"
                "-DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/work/${name}-${case}"
                -P "${aiformat_cxx_baseline_script}")
        set_tests_properties(${test_name} PROPERTIES
            LABELS cxx_baseline
            SKIP_REGULAR_EXPRESSION "cxx_baseline: skip"
            TIMEOUT 300)
    endforeach()
endfunction()

aiformat_add_cxx_baseline_tests(gcc gcc g++)
aiformat_add_cxx_baseline_tests(clang clang clang++)
