#include "ludiars/contract.h"

#include <gtest/gtest.h>

#include <cstdio>

// quick_enforce の契約テスト (§C5.9)。ハンドラを呼ばずにその場で停止することを確かめる。

namespace {

static_assert(LUDIARS_CONTRACT_SEMANTIC == 2, "このテストは quick_enforce でビルドする");

void must_not_run(const ludiars::contract::Violation& /*v*/) noexcept {
    std::fprintf(stderr, "handler-was-called\n");
}

int checked_positive(int value) {
    LUDIARS_PRE(value > 0);
    return value;
}

TEST(ContractQuickEnforce, SatisfiedContractsDoNothing) { EXPECT_EQ(checked_positive(1), 1); }

TEST(ContractQuickEnforce, StopsWithoutCallingTheHandler) {
    // 停止は std::abort() (SIGABRT)。ハンドラの出力が無いことを確かめる。
    EXPECT_DEATH(
        {
            ludiars::contract::set_handler(&must_not_run);
            checked_positive(0);
        },
        "^$");
}

}  // namespace
