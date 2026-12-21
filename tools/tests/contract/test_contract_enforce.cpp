#include "ludiars/contract.h"

#include <gtest/gtest.h>

#include <cstdio>

// 契約マクロの契約テスト (§C5.9)。enforce で、違反がハンドラに届いてから停止することを確かめる。

namespace {

static_assert(LUDIARS_CONTRACT_SEMANTIC == 1, "このテストは enforce でビルドする");

constexpr int checked_half(int value) {
    LUDIARS_PRE(value >= 0);
    LUDIARS_PRE(value % 2 == 0);
    const int result = value / 2;
    LUDIARS_POST(result <= value);
    return result;
}

// 違反しない限り定数評価できる (constexpr 関数に書いてよい)。
static_assert(checked_half(8) == 4);

// 違反を記録して標準エラーへ書く。戻ったあとは contract.h が std::abort() する。
void recording_handler(const ludiars::contract::Violation& v) noexcept {
    std::fprintf(stderr, "recorded kind=%s comment=[%s] line=%u\n", ludiars::contract::to_string(v.kind), v.comment,
                 static_cast<unsigned>(v.location.line()));
}

int call_half(int value) { return checked_half(value); }

void hit_assert(int value) { LUDIARS_ASSERT(value != 3); }

class ContractEnforce : public ::testing::Test {
protected:
    void TearDown() override { ludiars::contract::set_handler(nullptr); }
};

TEST_F(ContractEnforce, SatisfiedContractsDoNothing) {
    EXPECT_EQ(call_half(10), 5);
    hit_assert(4);
}

TEST_F(ContractEnforce, DefaultHandlerReportsKindAndConditionThenAborts) {
    EXPECT_DEATH(call_half(-2), R"(contract violation \(pre\): value >= 0 at .*test_contract_enforce\.cpp)");
    EXPECT_DEATH(call_half(3), R"(contract violation \(pre\): value % 2 == 0)");
    EXPECT_DEATH(hit_assert(3), R"(contract violation \(assert\): value != 3)");
}

TEST_F(ContractEnforce, ReplacedHandlerReceivesViolationBeforeAbort) {
    EXPECT_DEATH(
        {
            ludiars::contract::set_handler(&recording_handler);
            call_half(-2);
        },
        R"(recorded kind=pre comment=\[value >= 0\] line=[0-9]+)");
}

TEST_F(ContractEnforce, SetHandlerReturnsPreviousAndNullResetsToDefault) {
    EXPECT_EQ(ludiars::contract::set_handler(&recording_handler), &ludiars::contract::default_handler);
    EXPECT_EQ(ludiars::contract::set_handler(nullptr), &recording_handler);
    EXPECT_EQ(ludiars::contract::set_handler(nullptr), &ludiars::contract::default_handler);
}

TEST_F(ContractEnforce, KindNamesFollowP2900) {
    EXPECT_STREQ(ludiars::contract::to_string(ludiars::contract::Kind::pre), "pre");
    EXPECT_STREQ(ludiars::contract::to_string(ludiars::contract::Kind::post), "post");
    EXPECT_STREQ(ludiars::contract::to_string(ludiars::contract::Kind::assertion), "assert");
}

}  // namespace
