#include "aiformat/leak/host_identifiers.h"
#include "leak_test_helpers.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

// 移行元: scripts/leak-checker/host-identifiers.test.mjs。各 TEST の上のコメントが元のテスト名。
// 値はすべて架空で、しかも組み立てて作る (ソースに直書きすると、この検査自体が反応する)。

namespace {

// NOLINTNEXTLINE(google-build-using-namespace): テスト対象の名前空間 (§C8.1)
using namespace aiformat::leak;
// NOLINTNEXTLINE(google-build-using-namespace): テストの補助 (§C8.1)
using namespace aiformat::leak::testing;

const std::string backslash(1, '\\');

[[nodiscard]] std::string ip(std::initializer_list<std::string_view> octets) {
    return join(octets, ".");
}
[[nodiscard]] std::string drive(std::string_view letter,
                                std::initializer_list<std::string_view> segments) {
    return std::string(letter) + ":" + backslash + join(segments, backslash);
}
[[nodiscard]] std::string slash_drive(std::string_view letter,
                                      std::initializer_list<std::string_view> segments) {
    return std::string(letter) + ":/" + join(segments, "/");
}
[[nodiscard]] std::string home(std::string_view root, std::string_view name,
                               std::string_view rest = "notes") {
    return "/" + std::string(root) + "/" + std::string(name) + "/" + std::string(rest);
}

// "finds concrete private, Tailscale and link-local host addresses"
TEST(HostIdentifiers, FindsConcretePrivateTailscaleAndLinkLocalHostAddresses) {
    EXPECT_TRUE(contains_private_ip("host " + ip({"10", "1", "2", "3"})));
    EXPECT_TRUE(contains_private_ip("ssh x@" + ip({"172", "20", "0", "9"}) + ":22"));
    EXPECT_TRUE(contains_private_ip("lan=" + ip({"192", "168", "7", "42"})));
    EXPECT_TRUE(contains_private_ip("tailnet " + ip({"100", "99", "1", "2"}) + "."));
    EXPECT_TRUE(contains_private_ip("link " + ip({"169", "254", "3", "4"})));
}

// "ignores loopback, unspecified, documentation, public and CIDR ranges"
TEST(HostIdentifiers, IgnoresLoopbackUnspecifiedDocumentationPublicAndCidrRanges) {
    EXPECT_FALSE(contains_private_ip(ip({"127", "0", "0", "1"})));
    EXPECT_FALSE(contains_private_ip(ip({"0", "0", "0", "0"})));
    EXPECT_FALSE(contains_private_ip(ip({"192", "0", "2", "10"})));
    EXPECT_FALSE(contains_private_ip(ip({"203", "0", "113", "5"})));
    EXPECT_FALSE(contains_private_ip(ip({"8", "8", "8", "8"})));
    EXPECT_FALSE(contains_private_ip(ip({"172", "32", "0", "1"}))) << "outside 172.16/12";
    EXPECT_FALSE(contains_private_ip(ip({"100", "128", "0", "1"}))) << "outside 100.64/10";
    EXPECT_FALSE(contains_private_ip(ip({"10", "0", "0", "0"}) + "/8"));
    EXPECT_FALSE(contains_private_ip(ip({"192", "168", "1", "7"}) + "/24"));
    EXPECT_FALSE(contains_private_ip(ip({"192", "168", "1", "255"}))) << "broadcast is not a host";
    EXPECT_FALSE(contains_private_ip("v" + ip({"10", "2", "3", "4"}) + ".5"))
        << "longer dotted version";
    EXPECT_FALSE(contains_private_ip(ip({"10", "300", "1", "1"})));
}

// "finds Windows drive paths and POSIX home directories"
TEST(HostIdentifiers, FindsWindowsDrivePathsAndPosixHomeDirectories) {
    EXPECT_TRUE(contains_local_path("cd " + slash_drive("E", {"Work", "repo"})));
    EXPECT_TRUE(contains_local_path("\"" + drive("C", {"Users", "someone", "file.txt"}) + "\""));
    EXPECT_TRUE(contains_local_path("open " + drive("D", {"data"})));
    EXPECT_TRUE(contains_local_path("log at " + home("Users", "someone")));
    EXPECT_TRUE(contains_local_path("(" + home("home", "builder") + ")"));
}

// "ignores placeholders, variables, home shorthand and URLs"
TEST(HostIdentifiers, IgnoresPlaceholdersVariablesHomeShorthandAndUrls) {
    EXPECT_FALSE(contains_local_path(drive("C", {"Users", "<name>", "x"})));
    EXPECT_FALSE(contains_local_path(slash_drive("C", {"Users", "${USER}"})));
    EXPECT_FALSE(contains_local_path(drive("C", {"<path>"})));
    EXPECT_FALSE(contains_local_path("%USERPROFILE%/x"));
    EXPECT_FALSE(contains_local_path("~/projects/x"));
    EXPECT_FALSE(contains_local_path(home("Users", "<name>")));
    EXPECT_FALSE(contains_local_path(home("home", "$USER")));
    EXPECT_FALSE(contains_local_path("https://example.com" + home("Users", "someone")));
    EXPECT_FALSE(contains_local_path("relative/home/x/y"));
    EXPECT_FALSE(contains_local_path("const re = /[a-z]:/;"));
}

// "category modes default to advisory and reject unknown names"
TEST(HostIdentifiers, CategoryModesDefaultToAdvisoryAndRejectUnknownNames) {
    // normalizeCategoryModes(undefined) に当たるのは、キーが無いときの既定値。
    const CategoryModes defaults;
    EXPECT_EQ(defaults.private_ip, CategoryMode::Advisory);
    EXPECT_EQ(defaults.site_name, CategoryMode::Advisory);

    const auto enforced = category_modes_from_json(parse(R"({"local-path": "enforce"})"));
    ASSERT_TRUE(enforced.has_value());
    EXPECT_EQ(enforced->local_path, CategoryMode::Enforce);
    const auto off = category_modes_from_json(parse(R"({"local-path": {"mode": "off"}})"));
    ASSERT_TRUE(off.has_value());
    EXPECT_EQ(off->local_path, CategoryMode::Off);

    expect_failure(category_modes_from_json(parse(R"({"privat-ip": "advisory"})")),
                   LeakError::InvalidCategories, "unknown category");
    expect_failure(category_modes_from_json(parse(R"({"private-ip": "block"})")),
                   LeakError::InvalidCategories, "advisory, enforce, or off");
    expect_failure(category_modes_from_json(parse("[]")), LeakError::InvalidCategories,
                   "must be an object");

    const std::vector<Detector> detectors =
        enabled_builtin_detectors(CategoryModes{.private_ip = CategoryMode::Off});
    ASSERT_EQ(detectors.size(), 1U);
    EXPECT_EQ(detectors[0].id, "local-path");
}

// ----
// ここから下は移行元に無いテスト。後読みを使う正規表現を手書きの照合に置き換えたので、境界を確かめる。
// ----

// IPV4 の後読み (?<![\w.]): 直前が英数字・`_`・`.` なら、そこからは始まらない。
TEST(HostIdentifiersBoundary, PrivateIpRequiresANonWordCharacterBefore) {
    const std::string address = ip({"10", "1", "2", "3"});
    EXPECT_TRUE(contains_private_ip(address));
    EXPECT_TRUE(contains_private_ip("(" + address + ")"));
    EXPECT_TRUE(contains_private_ip("=" + address));
    EXPECT_TRUE(contains_private_ip("日本語" + address + "です")); // 非 ASCII は \w ではない
    EXPECT_FALSE(contains_private_ip("x" + address));
    EXPECT_FALSE(contains_private_ip("_" + address));
    EXPECT_FALSE(contains_private_ip("9" + address)) << "4 桁の並びは 1 つのオクテットにならない";
    EXPECT_FALSE(contains_private_ip("." + address));
    EXPECT_FALSE(contains_private_ip("1." + address)) << "5 つ組の後ろ 4 つは取らない";
}

// IPV4 の先読み (?!\w|\.\d|\/\d): 後ろに英数字、`.数字`、`/数字` が続く並びは対象外。
TEST(HostIdentifiersBoundary, PrivateIpRejectsLongerTokensAfter) {
    const std::string address = ip({"192", "168", "7", "42"});
    EXPECT_TRUE(contains_private_ip(address + "."));
    EXPECT_TRUE(contains_private_ip(address + ".x"))
        << "`.` の後ろが数字でなければ文末のピリオドと同じ";
    EXPECT_TRUE(contains_private_ip(address + "/"));
    EXPECT_TRUE(contains_private_ip(address + "/x"));
    EXPECT_TRUE(contains_private_ip(address + ":8080"));
    EXPECT_TRUE(contains_private_ip(address + "-"));
    EXPECT_FALSE(contains_private_ip(address + "a"));
    EXPECT_FALSE(contains_private_ip(address + "_"));
    EXPECT_FALSE(contains_private_ip(address + "/2"));
    EXPECT_FALSE(contains_private_ip(address + ".1"));
    EXPECT_FALSE(contains_private_ip(ip({"192", "168", "7", "4200"}))) << "4 桁のオクテット";
    EXPECT_FALSE(contains_private_ip(ip({"192", "1680", "7", "42"})));
}

TEST(HostIdentifiersBoundary, PrivateIpRangesAreExact) {
    EXPECT_TRUE(contains_private_ip(ip({"172", "16", "0", "1"})));
    EXPECT_TRUE(contains_private_ip(ip({"172", "31", "255", "254"})));
    EXPECT_FALSE(contains_private_ip(ip({"172", "15", "0", "1"})));
    EXPECT_TRUE(contains_private_ip(ip({"100", "64", "0", "1"})));
    EXPECT_TRUE(contains_private_ip(ip({"100", "127", "0", "1"})));
    EXPECT_FALSE(contains_private_ip(ip({"100", "63", "0", "1"})));
    EXPECT_FALSE(contains_private_ip(ip({"192", "169", "0", "1"})));
    EXPECT_FALSE(contains_private_ip(ip({"169", "253", "0", "1"})));
    EXPECT_FALSE(contains_private_ip(ip({"10", "0", "0", "0"}))) << "末尾 .0 はネットワークの表記";
    EXPECT_TRUE(contains_private_ip(ip({"010", "001", "002", "003"})))
        << "先頭の 0 は数値として読む";
    EXPECT_FALSE(contains_private_ip(ip({"10", "256", "1", "1"})));
    EXPECT_FALSE(contains_private_ip(ip({"10", "1", "2"})));
    EXPECT_FALSE(contains_private_ip(""));
}

// 対象外の並びの後ろにある 2 つ目のアドレスも見つける。
TEST(HostIdentifiersBoundary, PrivateIpScansPastEarlierNonMatches) {
    const std::string public_address = ip({"8", "8", "8", "8"});
    const std::string private_address = ip({"10", "9", "8", "7"});
    EXPECT_TRUE(contains_private_ip(public_address + " " + private_address));
    EXPECT_TRUE(contains_private_ip("v" + ip({"1", "2", "3", "4"}) + ".5 then " + private_address));
    EXPECT_TRUE(contains_private_ip(ip({"10", "0", "0", "0"}) + "/8 gw " + private_address));
    EXPECT_FALSE(contains_private_ip(public_address + " " + ip({"127", "0", "0", "1"})));
}

// DRIVE_PATH の後読み (?<![A-Za-z0-9_]) と、区切りに入らない文字。
TEST(HostIdentifiersBoundary, DrivePathRequiresAStandaloneDriveLetter) {
    const std::string path = slash_drive("E", {"Work", "repo"});
    EXPECT_TRUE(contains_local_path(path));
    EXPECT_TRUE(contains_local_path("=" + path));
    EXPECT_TRUE(contains_local_path("パス" + path));
    EXPECT_FALSE(contains_local_path("https" + std::string("://example.com/a")));
    EXPECT_FALSE(contains_local_path("file" + path.substr(1)))
        << "英字の続きの 1 文字はドライブではない";
    EXPECT_FALSE(contains_local_path("x_" + path));
    EXPECT_FALSE(contains_local_path("E:")) << "区切りが無い";
    EXPECT_FALSE(contains_local_path("E:" + backslash)) << "区切りの後ろが空";
    EXPECT_FALSE(contains_local_path("E:/ next")) << "区切りの後ろが空白";
    EXPECT_FALSE(contains_local_path("E:/\xE3\x80\x80next")) << "全角空白も区切りを終える";
    EXPECT_TRUE(contains_local_path("E:" + backslash + backslash + "data"))
        << "エスケープされた区切り";
    EXPECT_TRUE(contains_local_path("E:///data"));
    EXPECT_TRUE(contains_local_path("E:/日本語"));
}

TEST(HostIdentifiersBoundary, DrivePathPlaceholdersAndUsers) {
    EXPECT_FALSE(contains_local_path(slash_drive("C", {"%VAR%", "x"})));
    EXPECT_FALSE(contains_local_path(slash_drive("C", {"{name}", "x"})));
    EXPECT_FALSE(contains_local_path(slash_drive("C", {"$HOME"})));
    EXPECT_FALSE(contains_local_path(slash_drive("C", {"users", "<name>"})))
        << "users は大文字小文字を区別しない";
    EXPECT_FALSE(contains_local_path(slash_drive("C", {"USERS"}))) << "名前の部分が無い";
    EXPECT_TRUE(contains_local_path(slash_drive("C", {"Users", "someone"})));
    EXPECT_TRUE(contains_local_path(slash_drive("C", {"Usersx", "<name>"})))
        << "Users でなければ 1 段目で決まる";
    // 1 つ目がプレースホルダでも、同じ行の 2 つ目が実在のパスなら当たる。
    EXPECT_TRUE(
        contains_local_path(slash_drive("C", {"<path>"}) + " " + slash_drive("D", {"data"})));
}

// POSIX_HOME の後読み (?<![\w.~\-/]) と、名前の後ろの `/`。
TEST(HostIdentifiersBoundary, HomePathBoundaries) {
    EXPECT_TRUE(contains_local_path(home("home", "builder")));
    EXPECT_TRUE(contains_local_path(" " + home("Users", "someone")));
    EXPECT_FALSE(contains_local_path("/home/builder")) << "名前の後ろに `/` が無い";
    EXPECT_FALSE(contains_local_path("/Home/builder/x")) << "Users / home は大文字小文字を区別する";
    EXPECT_FALSE(contains_local_path("/users/someone/x"));
    EXPECT_FALSE(contains_local_path("~" + home("home", "builder")));
    EXPECT_FALSE(contains_local_path("." + home("home", "builder")));
    EXPECT_FALSE(contains_local_path("-" + home("home", "builder")));
    EXPECT_FALSE(contains_local_path("/" + home("home", "builder")));
    EXPECT_FALSE(contains_local_path("x" + home("home", "builder")));
    EXPECT_FALSE(contains_local_path("/home//x")) << "名前が空";
    EXPECT_FALSE(contains_local_path("/home/a b/x")) << "名前に空白は入らない";
    EXPECT_FALSE(contains_local_path("/home/%USER%/x"));
    EXPECT_FALSE(contains_local_path("/home/{user}/x"));
    EXPECT_TRUE(contains_local_path("/home/<x>/ and " + home("home", "builder")));
}

TEST(HostIdentifiersBoundary, DetectorMatchesByKind) {
    const std::string address = ip({"10", "1", "2", "3"});
    EXPECT_TRUE(
        detector_matches(Detector{.id = "private-ip", .kind = FindingKind::PrivateIp}, address));
    EXPECT_FALSE(
        detector_matches(Detector{.id = "local-path", .kind = FindingKind::LocalPath}, address));
    EXPECT_FALSE(detector_matches(Detector{.id = "x", .kind = FindingKind::MachineName}, address));
}

TEST(HostIdentifiersBoundary, KindNamesRoundTrip) {
    for (const FindingKind kind :
         {FindingKind::Keyword, FindingKind::PrivateIp, FindingKind::LocalPath,
          FindingKind::MachineName, FindingKind::SiteName}) {
        EXPECT_EQ(finding_kind_from_string(to_string(kind)), kind);
    }
    EXPECT_FALSE(finding_kind_from_string("hostname").has_value());
    EXPECT_FALSE(finding_kind_from_string("").has_value());
}

// 外部由来の入力 (語ファイルの categories) の崩れた形。
TEST(HostIdentifiersBoundary, CategoryModesRejectMalformedDeclarations) {
    for (const std::string_view text : {"null", "\"enforce\"", "42", "[\"private-ip\"]"}) {
        expect_failure(category_modes_from_json(parse(text)), LeakError::InvalidCategories,
                       "must be an object");
    }
    for (const std::string_view text :
         {R"({"private-ip": null})", R"({"private-ip": 1})", R"({"private-ip": {}})",
          R"({"private-ip": {"mode": 1}})", R"({"private-ip": ["off"]})",
          R"({"private-ip": "OFF"})", R"({"private-ip": ""})"}) {
        expect_failure(category_modes_from_json(parse(text)), LeakError::InvalidCategories,
                       "advisory, enforce, or off");
    }
    // keyword は扱いを選べる種類ではない。
    expect_failure(category_modes_from_json(parse(R"({"keyword": "off"})")),
                   LeakError::InvalidCategories, "unknown category");
    // 数字だけの鍵は、Node 版 (Object.entries)
    // では先に列挙される。先に書いた種類の誤りより前に報告する。
    expect_failure(category_modes_from_json(parse(R"({"private-ip": "block", "7": "off"})")),
                   LeakError::InvalidCategories, "unknown category");

    const auto all = category_modes_from_json(parse(
        R"({"private-ip": "off", "local-path": "enforce", "machine-name": {"mode": "enforce"}, "site-name": "advisory"})"));
    ASSERT_TRUE(all.has_value());
    EXPECT_EQ(all->private_ip, CategoryMode::Off);
    EXPECT_EQ(all->local_path, CategoryMode::Enforce);
    EXPECT_EQ(all->machine_name, CategoryMode::Enforce);
    EXPECT_EQ(all->site_name, CategoryMode::Advisory);
    EXPECT_TRUE(category_modes_from_json(parse("{}")).has_value());
}

} // namespace
