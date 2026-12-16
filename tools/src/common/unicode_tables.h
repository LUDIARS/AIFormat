#pragma once

#include <cstdint>
#include <span>

// text.cpp が使う Unicode の表 (実体は unicode_tables.cpp)。

namespace aiformat::common::detail {

// 閉区間 [first, last]。
struct CodePointRange {
    char32_t first;
    char32_t last;
};

// first から last まで step おきの文字を、delta を足した文字へ写す。
struct CaseMappingRange {
    char32_t first;
    char32_t last;
    std::uint8_t step;
    std::int32_t delta;
};

[[nodiscard]] std::span<const CodePointRange> letter_or_number_ranges() noexcept;
[[nodiscard]] std::span<const CodePointRange> cased_ranges() noexcept;
[[nodiscard]] std::span<const CodePointRange> case_ignorable_ranges() noexcept;
[[nodiscard]] std::span<const CaseMappingRange> lowercase_mappings() noexcept;
[[nodiscard]] std::span<const CaseMappingRange> regex_upper_unit_mappings() noexcept;
[[nodiscard]] std::span<const CaseMappingRange> case_fold_mappings() noexcept;
// ASCII 128 文字の ICU 照合の一次重み (0 は比較で無視する文字)。
[[nodiscard]] std::span<const std::uint8_t> ascii_collation_primary() noexcept;

} // namespace aiformat::common::detail
