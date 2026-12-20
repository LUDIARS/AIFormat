#include "aiformat/stub_scan/scanner.h"

#include <gtest/gtest.h>

namespace {

using aiformat::stub_scan::scan;

TEST(StubScan, KeepsNewCoordinatesAcrossHunksAndHeaderLikeContent) {
    const auto result = scan(
        "diff --git one one\n--- one\n+++ one\n"
        "@@ -1,3 +1,4 @@\n // TODO: existing\n-# FIXME\n+++ content\n+// stub\n last\n"
        "@@ -22 +23 @@\n-old\n\\ No newline at end of file\n+/*FixMe*/\n"
        "\\ No newline at end of file\n"
        "diff --git two two\n--- /dev/null\n+++ two\n@@ -0,0 +1 @@\n+#TODO(x)\n");
    ASSERT_TRUE(result);
    ASSERT_EQ(result->size(), 3U);
    EXPECT_EQ(result->front().path, "one");
    EXPECT_EQ(result->front().line, 3U);
    EXPECT_EQ(result->front().kind, "STUB");
    EXPECT_EQ((*result)[1].line, 23U);
    EXPECT_EQ((*result)[1].kind, "FIXME");
    EXPECT_EQ(result->back().path, "two");
    EXPECT_EQ(result->back().line, 1U);
    EXPECT_EQ(result->back().kind, "TODO");
}

TEST(StubScan, IgnoresWordPrefixesAndSuppressesOnlyTheMarkedLine) {
    const auto result = scan(
        "+++ src\n@@ -0,0 +1,7 @@\n+// TODO_list\n+# stubbed\n+//Fixme2\n"
        "+// STUB [stub-scan:allow] \r\n+raise NotImplementedErrorExtra\n"
        "+const int value = 42; // todo: check\n+ * FIXME\n");
    ASSERT_TRUE(result);
    ASSERT_EQ(result->size(), 2U);
    EXPECT_EQ(result->front().line, 6U);
    EXPECT_EQ(result->front().kind, "TODO");
    EXPECT_EQ(result->back().line, 7U);
    EXPECT_EQ(result->back().kind, "FIXME");
}

TEST(StubScan, SkipsQuotedExamplesButReadsFollowingComments) {
    const auto result = scan(
        "+++ src\n@@ -0,0 +1,3 @@\n+print('# TODO')\n"
        "+auto s = \"escaped \\\" // STUB\";\n+f(\"// TODO\");//FIXME\n");
    ASSERT_TRUE(result);
    ASSERT_EQ(result->size(), 1U);
    EXPECT_EQ(result->front().line, 3U);
    EXPECT_EQ(result->front().kind, "FIXME");
}

TEST(StubScan, DetectsExplicitUnimplementedCode) {
    const auto result = scan(
        "+++ src\n@@ -0,0 +1,4 @@\n+    raise NotImplementedError()\n"
        "+throw new NotImplementedException();\n+unimplemented!();\n+todo!(\"x\")\n");
    ASSERT_TRUE(result);
    ASSERT_EQ(result->size(), 4U);
    for (const auto& finding : *result) EXPECT_EQ(finding.kind, "STUB");
}

TEST(StubScan, FailsClosedForMissingPathBadNumbersAndTruncatedHunks) {
    EXPECT_FALSE(scan("@@ -1 +1 @@\n-a\n+b\n"));
    EXPECT_FALSE(scan("+++ a\n@@ -1 +9999999999999999999999 @@\n"));
    EXPECT_FALSE(scan("+++ a\n@@ -1 +2,2 @@\n-a\n+// STUB\n"));
    EXPECT_FALSE(scan("+++ a\n@@ -0,0 +1 @@\n-a\n"));
}

} // namespace
