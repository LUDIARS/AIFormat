#include "aiformat/common/json.h"

#include <gtest/gtest.h>

#include <string>

namespace {

using aiformat::common::CommonError;
using aiformat::common::Json;
using aiformat::common::parse_json;
using aiformat::common::serialize_json;

TEST(Json, ParsesAnObjectAndKeepsKeyOrder) {
    const auto parsed = parse_json(R"({"zeta": 1, "alpha": [true, null, "x"]})");
    ASSERT_TRUE(parsed.has_value());
    ASSERT_TRUE(parsed->is_object());
    const auto text = serialize_json(*parsed, 0);
    ASSERT_TRUE(text.has_value());
    EXPECT_EQ(*text, R"({"zeta":1,"alpha":[true,null,"x"]})");
}

TEST(Json, RejectsMalformedInputWithoutThrowing) {
    for (const std::string_view text :
         {"", "{", "[1,]", "{\"a\":}", "nul", "{} trailing", "'single'"}) {
        const auto parsed = parse_json(text);
        ASSERT_FALSE(parsed.has_value()) << text;
        EXPECT_EQ(parsed.error().code, CommonError::InvalidJson);
    }
}

// JSON.parse は BOM 付きの入力を拒否する。Node 版と同じにする。
TEST(Json, RejectsAByteOrderMark) {
    const auto parsed = parse_json("\xEF\xBB\xBF{}");
    ASSERT_FALSE(parsed.has_value());
    EXPECT_EQ(parsed.error().code, CommonError::InvalidJson);
}

TEST(Json, RejectsInvalidUtf8) {
    const auto parsed = parse_json("{\"a\": \"\xFF\"}");
    ASSERT_FALSE(parsed.has_value());
    EXPECT_EQ(parsed.error().code, CommonError::InvalidJson);
}

// 設定ファイルには登録語が入っている。失敗の文言に入力の一部を出さない。
TEST(Json, FailureMessageDoesNotQuoteTheInput) {
    const auto parsed = parse_json(R"({"keywords": ["hidden-term-value" )");
    ASSERT_FALSE(parsed.has_value());
    EXPECT_EQ(parsed.error().message.find("hidden-term-value"), std::string::npos);
}

TEST(Json, DeeplyNestedInputDoesNotOverflowTheStack) {
    const std::string deep = std::string(200000, '[') + std::string(200000, ']');
    const auto parsed = parse_json(deep);
    EXPECT_TRUE(parsed.has_value());
}

// JSON.stringify(value, null, 2) と同じ形。
TEST(Json, SerializesWithTwoSpaceIndent) {
    Json value = Json::object();
    value["script"] = "audit";
    value["gate"] = true;
    value["findings"] = Json::array();
    value["metrics"] = Json::object();
    value["metrics"]["count"] = 2;
    value["list"] = Json::array({1, "two"});
    const auto text = serialize_json(value);
    ASSERT_TRUE(text.has_value());
    EXPECT_EQ(*text,
              "{\n"
              "  \"script\": \"audit\",\n"
              "  \"gate\": true,\n"
              "  \"findings\": [],\n"
              "  \"metrics\": {\n"
              "    \"count\": 2\n"
              "  },\n"
              "  \"list\": [\n"
              "    1,\n"
              "    \"two\"\n"
              "  ]\n"
              "}");
}

TEST(Json, SerializesNonAsciiAsIsAndEscapesControlCharacters) {
    Json value = Json::object();
    value["text"] = "日本語\n\x01\"\\";
    const auto text = serialize_json(value, 0);
    ASSERT_TRUE(text.has_value());
    EXPECT_EQ(*text, "{\"text\":\"日本語\\n\\u0001\\\"\\\\\"}");
}

TEST(Json, ReplacesInvalidUtf8WhenSerializing) {
    Json value = Json::object();
    value["text"] = std::string("a\xFF") + "b";
    const auto text = serialize_json(value, 0);
    ASSERT_TRUE(text.has_value());
    EXPECT_EQ(*text,
              "{\"text\":\"a\xEF\xBF\xBD"
              "b\"}");
}

} // namespace
