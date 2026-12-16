#include "aiformat/common/sha256.h"

#include <gtest/gtest.h>

#include <string>

namespace {

using aiformat::common::sha256_hex;

// FIPS 180-4 の例。
TEST(Sha256, MatchesKnownVectors) {
    const auto empty = sha256_hex("");
    ASSERT_TRUE(empty.has_value());
    EXPECT_EQ(*empty, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");

    const auto abc = sha256_hex("abc");
    ASSERT_TRUE(abc.has_value());
    EXPECT_EQ(*abc, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");

    const auto longer = sha256_hex("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq");
    ASSERT_TRUE(longer.has_value());
    EXPECT_EQ(*longer, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
}

TEST(Sha256, HashesBytesIncludingNul) {
    const std::string with_nul("a\0b", 3);
    const auto digest = sha256_hex(with_nul);
    ASSERT_TRUE(digest.has_value());
    EXPECT_EQ(digest->size(), 64U);
    EXPECT_NE(*digest, *sha256_hex("a"));
}

} // namespace
