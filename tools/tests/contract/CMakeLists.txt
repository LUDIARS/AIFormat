# ludiars/contract.h (AIFormat/cpp/include。RULE_CODE_CPP §C5.9) のテスト。
# tools/ は AIFormat 自身なので、同期コピーを作らず正本を直接 include する。
set(_aiformat_contract_include "${PROJECT_SOURCE_DIR}/../cpp/include")

# 評価方式はビルド全体で 1 つにする規則 (§C4.10) の例外として、この 2 つの実行ファイルだけは
# baseline がビルド全体に付けた LUDIARS_CONTRACT_SEMANTIC を外して付け直す。どちらも他の TU と
# 同じ実行ファイルにリンクしないので、LUDIARS_CXX_CONTRACTS がどちらの値でも両方の方式を検査できる。
function(_aiformat_contract_test name semantic)
    aiformat_add_test(${name} MODULE contract SOURCES test_${name}.cpp)
    target_include_directories(aiformat_test_${name} PRIVATE "${_aiformat_contract_include}")
    if(CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
        target_compile_options(aiformat_test_${name} PRIVATE
            /ULUDIARS_CONTRACT_SEMANTIC "/DLUDIARS_CONTRACT_SEMANTIC=${semantic}")
    else()
        target_compile_options(aiformat_test_${name} PRIVATE
            -ULUDIARS_CONTRACT_SEMANTIC "-DLUDIARS_CONTRACT_SEMANTIC=${semantic}")
    endif()
endfunction()

_aiformat_contract_test(contract_enforce 1)
_aiformat_contract_test(contract_quick_enforce 2)
