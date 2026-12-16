#include "aiformat/leak/keyword_config.h"
#include "aiformat/testing/temp_directory.h"
#include "leak_test_helpers.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

// 移行元: scripts/leak-checker/keyword-config.test.mjs。各 TEST の上のコメントが元のテスト名。

namespace {

// NOLINTNEXTLINE(google-build-using-namespace): テスト対象の名前空間 (§C8.1)
using namespace aiformat::leak;
// NOLINTNEXTLINE(google-build-using-namespace): テストの補助 (§C8.1)
using namespace aiformat::leak::testing;
using aiformat::testing::TempDirectory;

// 語ファイルを一時ディレクトリに書いて、そのパスを返す。
[[nodiscard]] std::string write_config(const TempDirectory& directory, std::string_view json) {
    directory.write_file("keywords.json", json);
    return directory.utf8() + "/keywords.json";
}

// "loads legacy strings and labelled keyword objects"
TEST(KeywordConfig, LoadsLegacyStringsAndLabelledKeywordObjects) {
    const TempDirectory directory("aiformat-keywords-");
    const std::string path = write_config(directory, R"({
        "keywords": ["legacy-term", {"id": "engagement-1", "value": "private-term"}],
        "ignore_patterns": ["docs/public-example.md"]
    })");
    const auto config = load_keyword_config(path);
    ASSERT_TRUE(config.has_value()) << config.error().message;
    ASSERT_EQ(config->keywords.size(), 2U);
    // /^keyword:[0-9a-f]{12}$/
    const std::string& legacy_id = config->keywords[0].id;
    ASSERT_EQ(legacy_id.size(), 20U);
    EXPECT_EQ(legacy_id.substr(0, 8), "keyword:");
    EXPECT_EQ(legacy_id.find_first_not_of("0123456789abcdef", 8), std::string::npos);
    EXPECT_EQ(config->keywords[1].id, "engagement-1");
    EXPECT_EQ(config->keywords[1].value, "private-term");
    EXPECT_EQ(config->keywords[1].match, KeywordMatch::Substring);
    EXPECT_FALSE(config->keywords[1].category.has_value());
    EXPECT_EQ(config->ignore_patterns, (std::vector<std::string>{"docs/public-example.md"}));
}

// "rejects malformed keyword configuration"
TEST(KeywordConfig, RejectsMalformedKeywordConfiguration) {
    const TempDirectory directory("aiformat-keywords-");
    const std::string path =
        write_config(directory, R"({"keywords": [{"id": "engagement-1"}], "ignore_patterns": []})");
    expect_failure(load_keyword_config(path), LeakError::InvalidKeywordConfig, "keyword value");
}

// "does not expose an external configuration path in read errors"
TEST(KeywordConfig, DoesNotExposeAnExternalConfigurationPathInReadErrors) {
    const TempDirectory directory;
    const std::string private_path = directory.utf8() + "/private-customer-name/missing.json";
    const auto config = load_keyword_config(private_path);
    ASSERT_FALSE(config.has_value());
    EXPECT_EQ(config.error().code, LeakError::CannotReadKeywordConfig);
    EXPECT_FALSE(contains(config.error().message, private_path));
    EXPECT_FALSE(contains(config.error().message, "private-customer-name"));
    EXPECT_EQ(config.error().message, "Cannot read keyword configuration.");
}

// "rejects labels that repeat any configured keyword value"
TEST(KeywordConfig, RejectsLabelsThatRepeatAnyConfiguredKeywordValue) {
    const std::vector<Keyword> keywords = {keyword("private-term-result", "private-term")};
    expect_failure(normalize_keywords(keywords), LeakError::InvalidKeywordConfig,
                   "must not contain a keyword value");
    expect_failure(
        keywords_from_json(parse(R"([{"id": "private-term-result", "value": "private-term"}])")),
        LeakError::InvalidKeywordConfig, "must not contain a keyword value");
}

// "redacts configured values in paths without changing neutral context"
TEST(KeywordConfig, RedactsConfiguredValuesInPathsWithoutChangingNeutralContext) {
    const std::vector<Keyword> keywords = {keyword("engagement-1", "PrivateTerm")};
    const auto redacted = redact_keyword_values("docs/PrivateTerm/design.md", keywords);
    ASSERT_TRUE(redacted.has_value());
    EXPECT_EQ(*redacted, "docs/[engagement-1]/design.md");
    EXPECT_FALSE(contains(*redacted, "PrivateTerm"));
}

// ---- ここから下は移行元に無いテスト。 ----

// 文字列だけの語の id は Node 版と同じ値になる (Node 22 で normalizeKeywords を実行した結果)。
TEST(KeywordConfigParity, OpaqueKeywordIdsEqualTheNodeImplementation) {
    const auto keywords =
        keywords_from_json(parse(R"(["legacy-term", "  Legacy-TERM-2  ", "ÉCOLE ΟΔΟΣ 日本"])"));
    ASSERT_TRUE(keywords.has_value()) << keywords.error().message;
    EXPECT_EQ((*keywords)[0].id, "keyword:affae35b0e2c");
    EXPECT_EQ((*keywords)[0].value, "legacy-term");
    EXPECT_EQ((*keywords)[1].value, "Legacy-TERM-2") << "前後の空白を落とし、大文字小文字は保つ";
    EXPECT_EQ((*keywords)[2].id, "keyword:a6e2142af058")
        << "非 ASCII は Unicode の小文字にしてからハッシュする";

    // 大文字小文字だけが違う語は同じ id になる (ハッシュの前に小文字にするため)。
    const auto upper = keywords_from_json(parse(R"(["  Legacy-TERM  "])"));
    ASSERT_TRUE(upper.has_value());
    EXPECT_EQ((*upper)[0].id, "keyword:affae35b0e2c");
}

// 失敗の文言は「何番目か」だけを言い、登録語の値を含まない。文言は Node 版と同じ。
TEST(KeywordConfigParity, FailureMessagesEqualTheNodeImplementationAndHideValues) {
    const auto message_of = [](std::string_view json) {
        const auto result = keywords_from_json(parse(json));
        EXPECT_FALSE(result.has_value());
        return result.has_value() ? std::string() : result.error().message;
    };
    EXPECT_EQ(message_of(R"({"keywords": []})"),
              "Invalid keyword configuration: keywords must be an array.");
    EXPECT_EQ(message_of(R"(["ok", "   "])"),
              "Invalid keyword value at index 1: expected a non-empty string.");
    EXPECT_EQ(message_of(R"([42])"), "Invalid keyword at index 0: expected a string or object.");
    EXPECT_EQ(message_of(R"([null])"), "Invalid keyword at index 0: expected a string or object.");
    EXPECT_EQ(message_of(R"([["nested"]])"),
              "Invalid keyword at index 0: expected a string or object.");
    EXPECT_EQ(message_of(R"([{"value": "secret-value-1"}])"),
              "Invalid keyword id at index 0: expected a non-empty string.");
    EXPECT_EQ(message_of(R"([{"id": 7, "value": "secret-value-1"}])"),
              "Invalid keyword id at index 0: expected a non-empty string.");
    EXPECT_EQ(message_of(R"([{"id": "a", "value": "  "}])"),
              "Invalid keyword value at index 0: expected a non-empty string.");
    EXPECT_EQ(message_of(R"([{"id": "a", "value": "secret-value-1", "match": "regex"}])"),
              R"(Invalid keyword match at index 0: expected "substring" or "token".)");
    EXPECT_EQ(message_of(R"([{"id": "a", "value": "secret-value-1", "match": 1}])"),
              R"(Invalid keyword match at index 0: expected "substring" or "token".)");
    EXPECT_EQ(message_of(R"([{"id": "a", "value": "secret-value-1", "category": "hostname"}])"),
              "Invalid keyword category at index 0.");
    EXPECT_EQ(message_of(R"([{"id": "a", "value": "secret-value-1", "category": null}])"),
              "Invalid keyword category at index 0.");
    EXPECT_EQ(message_of(R"([{"id": "a", "value": "secret-value-1", "category": "private-ip"}])"),
              "Invalid keyword category at index 0.");
    EXPECT_EQ(
        message_of(
            R"([{"id": "same", "value": "secret-value-1"}, {"id": "same", "value": "secret-value-2"}])"),
        "Duplicate keyword id at index 1.");
    EXPECT_EQ(
        message_of(
            R"([{"id": "ok", "value": "secret-value-1"}, {"id": "has-SECRET-VALUE-1", "value": "zz"}])"),
        "Keyword id at index 1 must not contain a keyword value.");

    for (
        const std::string_view json :
        {R"([{"id": "a", "value": "secret-value-1", "match": "regex"}])",
         R"([{"id": "ok", "value": "secret-value-1"}, {"id": "has-SECRET-VALUE-1", "value": "zz"}])",
         R"([{"id": "same", "value": "secret-value-1"}, {"id": "same", "value": "secret-value-2"}])"}) {
        EXPECT_FALSE(contains(message_of(json), "secret-value"))
            << "the failure message must not carry a value";
    }
}

TEST(KeywordConfigParity, AcceptsMatchAndCategory) {
    const auto keywords = keywords_from_json(parse(R"([
        {"id": " site-001 ", "value": " zz-site ", "category": "site-name", "match": "token"},
        {"id": "machine-001", "value": "zz-host", "category": "machine-name", "match": null},
        {"id": "plain", "value": "zz-plain", "match": "substring"}
    ])"));
    ASSERT_TRUE(keywords.has_value()) << keywords.error().message;
    EXPECT_EQ((*keywords)[0].id, "site-001");
    EXPECT_EQ((*keywords)[0].value, "zz-site");
    EXPECT_EQ((*keywords)[0].match, KeywordMatch::Token);
    EXPECT_EQ((*keywords)[0].category, FindingKind::SiteName);
    EXPECT_EQ((*keywords)[1].match, KeywordMatch::Substring) << "match が null なら substring";
    EXPECT_EQ((*keywords)[1].category, FindingKind::MachineName);
    EXPECT_FALSE((*keywords)[2].category.has_value());
}

// 型のある語の並びも同じ規則で検証する。
TEST(KeywordConfigParity, TypedKeywordsFollowTheSameRules) {
    const std::vector<Keyword> padded = {keyword("  id-1 ", " value-1\t")};
    const auto normalized = normalize_keywords(padded);
    ASSERT_TRUE(normalized.has_value());
    EXPECT_EQ((*normalized)[0].id, "id-1");
    EXPECT_EQ((*normalized)[0].value, "value-1");

    expect_failure(normalize_keywords(std::vector<Keyword>{keyword("", "term")}),
                   LeakError::InvalidKeywordConfig, "Invalid keyword id at index 0");
    expect_failure(normalize_keywords(std::vector<Keyword>{keyword("a", " ")}),
                   LeakError::InvalidKeywordConfig, "Invalid keyword value at index 0");
    expect_failure(
        normalize_keywords(std::vector<Keyword>{keyword("same", "one"), keyword("same", "two")}),
        LeakError::InvalidKeywordConfig, "Duplicate keyword id at index 1.");
    Keyword wrong_category = keyword("a", "zz-term");
    wrong_category.category = FindingKind::PrivateIp;
    expect_failure(normalize_keywords(std::vector<Keyword>{wrong_category}),
                   LeakError::InvalidKeywordConfig, "Invalid keyword category at index 0.");
    EXPECT_TRUE(normalize_keywords(std::vector<Keyword>{}).has_value());
}

// Node 22 で redactKeywordValues を実行した結果と同じ。
TEST(KeywordConfigParity, RedactionEqualsTheNodeImplementation) {
    const std::vector<Keyword> keywords = {keyword("short", "PrivateTerm"),
                                           keyword("long", "privateterm-long"),
                                           keyword("gr", "οδος")};
    const auto redacted = redact_keyword_values(
        "x PRIVATETERM y privateterm-long z Straße STRASSE ΟΔΟΣ οδοσ", keywords);
    ASSERT_TRUE(redacted.has_value()) << redacted.error().message;
    // 長い語を先に置き換える。ς と σ と Σ は同一視する。ß と SS は同一視しない。
    EXPECT_EQ(*redacted, "x [short] y [long] z Straße STRASSE [gr] [gr]");
}

TEST(KeywordConfigParity, RedactionEdgeCases) {
    const std::vector<Keyword> keywords = {keyword("k1", "abc")};
    EXPECT_EQ(*redact_keyword_values("", keywords), "");
    EXPECT_EQ(*redact_keyword_values("abcabc ABCx aBc", keywords), "[k1][k1] [k1]x [k1]");
    EXPECT_EQ(*redact_keyword_values("ab", keywords), "ab");
    EXPECT_EQ(*redact_keyword_values("no match here", keywords), "no match here");
    // 空の text は語の検証をせずに返す (Node 版と同じ)。空でなければ検証する。
    const std::vector<Keyword> invalid = {keyword("", "abc")};
    EXPECT_TRUE(redact_keyword_values("", invalid).has_value());
    expect_failure(redact_keyword_values("abc", invalid), LeakError::InvalidKeywordConfig,
                   "keyword id");
    // 正規表現で特別な文字を含む値も、文字どおりに探す。
    const std::vector<Keyword> special = {keyword("k2", "a.b*c(d)[e]")};
    EXPECT_EQ(*redact_keyword_values("xa.b*c(d)[e]y axb*c(d)[e]", special), "x[k2]y axb*c(d)[e]");
}

// id に `$&` などがあっても、当たった値を出力に戻さない (Node 版は String.prototype.replace
// の置換パターンとして 解釈し、値を戻してしまう。ここは意図して違える)。
TEST(KeywordConfigParity, RedactionInsertsTheIdLiterally) {
    const std::vector<Keyword> keywords = {keyword("id$&", "PrivateTerm")};
    const auto redacted = redact_keyword_values("see PrivateTerm here", keywords);
    ASSERT_TRUE(redacted.has_value());
    EXPECT_EQ(*redacted, "see [id$&] here");
    EXPECT_FALSE(contains(*redacted, "PrivateTerm"));
}

// 語ファイル (外部由来の入力) の崩れた形。どれも例外を漏らさず、失敗として返る。
TEST(KeywordConfigParity, RejectsMalformedConfigurationFiles) {
    const auto message_of = [](std::string_view text) {
        const auto result = parse_keyword_config(text);
        EXPECT_FALSE(result.has_value());
        return result.has_value() ? std::string() : result.error().message;
    };
    EXPECT_EQ(message_of(""), "Invalid keyword configuration: malformed JSON.");
    EXPECT_EQ(message_of("{\"keywords\": [\"secret-value-1\""),
              "Invalid keyword configuration: malformed JSON.");
    EXPECT_EQ(message_of("\xEF\xBB\xBF{}"), "Invalid keyword configuration: malformed JSON.")
        << "BOM 付き";
    EXPECT_EQ(message_of("{\"keywords\": [\"\xFF\"]}"),
              "Invalid keyword configuration: malformed JSON.");
    EXPECT_EQ(message_of("[]"), "Invalid keyword configuration: expected a JSON object.");
    EXPECT_EQ(message_of("null"), "Invalid keyword configuration: expected a JSON object.");
    EXPECT_EQ(message_of("\"text\""), "Invalid keyword configuration: expected a JSON object.");
    EXPECT_EQ(message_of(R"({"ignore_patterns": "docs"})"),
              "Invalid keyword configuration: ignore_patterns must be an array of strings.");
    EXPECT_EQ(message_of(R"({"ignore_patterns": ["a", 1]})"),
              "Invalid keyword configuration: ignore_patterns must be an array of strings.");
    EXPECT_EQ(message_of(R"({"keywords": "x"})"),
              "Invalid keyword configuration: keywords must be an array.");
    EXPECT_EQ(message_of(R"({"categories": null})"),
              "Confidential term categories must be an object.");
    EXPECT_EQ(message_of(R"({"workspaceRoots": null})"),
              "Confidential term workspaceRoots must be an array.");
    // ignore_patterns の形 → keywords → categories → workspaceRoots の順に調べる。
    EXPECT_EQ(message_of(
                  R"({"workspaceRoots": 1, "categories": 1, "keywords": 1, "ignore_patterns": 1})"),
              "Invalid keyword configuration: ignore_patterns must be an array of strings.");
    EXPECT_EQ(message_of(R"({"workspaceRoots": 1, "categories": 1, "keywords": 1})"),
              "Invalid keyword configuration: keywords must be an array.");
    EXPECT_EQ(message_of(R"({"workspaceRoots": 1, "categories": 1})"),
              "Confidential term categories must be an object.");
}

TEST(KeywordConfigParity, AppliesDefaultsForMissingOrNullMembers) {
    const auto empty = parse_keyword_config("{}");
    ASSERT_TRUE(empty.has_value());
    EXPECT_TRUE(empty->keywords.empty());
    EXPECT_TRUE(empty->ignore_patterns.empty());
    EXPECT_TRUE(empty->workspace_roots.empty());
    EXPECT_EQ(empty->categories.private_ip, CategoryMode::Advisory);

    const auto with_nulls = parse_keyword_config(R"({"keywords": null, "ignore_patterns": null})");
    ASSERT_TRUE(with_nulls.has_value());
    EXPECT_TRUE(with_nulls->keywords.empty());

    // ignore_patterns は前後の空白を落とし、空になったものを捨てる。
    const auto patterns =
        parse_keyword_config(R"({"ignore_patterns": [" docs/a.md ", "", "   ", "b/**"]})");
    ASSERT_TRUE(patterns.has_value());
    EXPECT_EQ(patterns->ignore_patterns, (std::vector<std::string>{"docs/a.md", "b/**"}));
}

} // namespace
