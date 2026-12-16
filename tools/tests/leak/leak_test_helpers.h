#pragma once

#include "aiformat/common/json.h"
#include "aiformat/leak/error.h"
#include "aiformat/leak/keyword_config.h"

#include <gtest/gtest.h>

#include <initializer_list>
#include <string>
#include <string_view>
#include <utility>

// aiformat_leak のテストが共有する補助。
//
// 検出器に当たる形の値 (IP アドレス、PC のフルパスなど) はソースに直書きせず、部品をつないで作る。
// 直書きすると、この検査自体がこのリポジトリの差分に反応する (移行元の Node のテストと同じ方針)。

namespace aiformat::leak::testing {

[[nodiscard]] inline std::string join(std::initializer_list<std::string_view> parts,
                                      std::string_view separator) {
    std::string joined;
    bool first = true;
    for (const std::string_view part : parts) {
        if (!first) joined.append(separator);
        joined.append(part);
        first = false;
    }
    return joined;
}

// JSON を 1 行の文字列にする。所見の比較 (Node の deepEqual に当たる)
// と、値が出ていないことの確認に使う。
[[nodiscard]] inline std::string to_text(const common::Json& json) {
    const auto text = common::serialize_json(json, 0);
    EXPECT_TRUE(text.has_value());
    return text ? *text : std::string();
}

[[nodiscard]] inline common::Json parse(std::string_view text) {
    const auto parsed = common::parse_json(text);
    EXPECT_TRUE(parsed.has_value()) << "test input is not valid JSON";
    return parsed ? *parsed : common::Json();
}

[[nodiscard]] inline bool contains(std::string_view text, std::string_view part) {
    return text.find(part) != std::string_view::npos;
}

// id と値だけを指定した語 (substring 一致、category 無し)。
[[nodiscard]] inline Keyword keyword(std::string id, std::string value,
                                     KeywordMatch match = KeywordMatch::Substring) {
    return Keyword{.id = std::move(id), .value = std::move(value), .match = match, .category = {}};
}

// 失敗の種類と、文言が part を含むことを確かめる (Node の assert.throws(fn, /part/) に当たる)。
template <class T>
void expect_failure(const LeakExpected<T>& result, LeakError code, std::string_view part) {
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code, code) << result.error().message;
    EXPECT_TRUE(contains(result.error().message, part)) << result.error().message;
}

} // namespace aiformat::leak::testing
