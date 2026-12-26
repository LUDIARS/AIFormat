#include "aiformat/stub/scanner.h"

#include <gtest/gtest.h>

#include <vector>

namespace {
using aiformat::stub::Finding;
using aiformat::stub::scan_patch;

TEST(StubScanner, CountsOnlyNewSideAndResetsPositionAcrossHunksAndFiles) {
    const auto findings = scan_patch(
        "+++ a.cpp\n@@ -1,3 +1,3 @@\n"
        " // TODO existing\n-// FIXME removed\n>++count; // STUB\n context\n" // stub-scan: ignore
        "@@ -9,0 +10 @@ function\n>/* FIXME */\n"                             // stub-scan: ignore
        "+++ docs.md\n@@ -0,0 +1 @@\n># TODO\n"                               // stub-scan: ignore
        "+++ b.py\n@@ -0,0 +1,2 @@\n>#TODO\n>raise NotImplementedError()\n"); // stub-scan: ignore
    ASSERT_TRUE(findings);
    const std::vector<Finding> expected = {{"a.cpp", 2, "STUB"},
                                           {"a.cpp", 10, "FIXME"},
                                           {"b.py", 1, "TODO"},
                                           {"b.py", 2, "NotImplementedError"}};
    EXPECT_EQ(*findings, expected);
}

TEST(StubScanner, ExclusionIsLocalAndRequiresExactSuffix) {
    const auto findings = scan_patch(
        "+++ x.rs\n@@ -0,0 +1,7 @@\n"
        ">// TODO // stub-scan: ignore  \r\n"        // stub-scan: ignore
        ">todo!(); # stub-scan: ignore\n"            // stub-scan: ignore
        ">// TODOs\n>mytodo!();\n"                   // stub-scan: ignore
        ">unimplemented!(); // stub-scan: ignored\n" // stub-scan: ignore
        ">todo!(); // FIXME\n>  * STUB\n");          // stub-scan: ignore
    ASSERT_TRUE(findings);
    const std::vector<Finding> expected = {{"x.rs", 5, "unimplemented!"}, // stub-scan: ignore
                                           {"x.rs", 6, "todo!"},          // stub-scan: ignore
                                           {"x.rs", 7, "STUB"}};
    EXPECT_EQ(*findings, expected);
}

TEST(StubScanner, RejectsInvalidOrTruncatedNewRanges) {
    EXPECT_FALSE(scan_patch("+++ a.cpp\n@@ -1 +x @@\n"));
    EXPECT_FALSE(scan_patch("+++ a.cpp\n@@ -1 +1,2 @@\n>one\n"));
    EXPECT_FALSE(scan_patch("+++ a.cpp\n@@ -1 +1 @@\n>one\n>two\n"));
}
} // namespace
