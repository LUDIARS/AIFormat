// 精度が重要でない値の型 (FORMAT_PRECISION.md)。C++17。各リポへ写して使う。
#pragma once

#include <type_traits>

namespace precision {

// Tag は、何の値で、なぜ粗くてよいかを表す型。why・lo・hi を持つ。
template <class T, class Tag>
class loose {
    static_assert(std::is_floating_point_v<T>, "番号、個数、ポインタ、真偽は loose にしない");
    static_assert(Tag::lo < Tag::hi, "範囲を書く");
    static_assert(Tag::why[0] != '\0', "粗くてよい理由を書く");

public:
    constexpr explicit loose(T value) noexcept : value_(value) {}

    // 普通の値へ戻す唯一の出口。範囲の外は端に、NaN は lo に直す。
    // -ffast-math では NaN の扱いを保証しない。
    [[nodiscard]] constexpr T settle() const noexcept {
        constexpr T lo = static_cast<T>(Tag::lo);
        constexpr T hi = static_cast<T>(Tag::hi);
        return value_ >= lo ? (value_ <= hi ? value_ : hi) : lo;
    }

    friend constexpr loose operator+(loose a, loose b) noexcept { return loose(a.value_ + b.value_); }
    friend constexpr loose operator-(loose a, loose b) noexcept { return loose(a.value_ - b.value_); }
    friend constexpr loose operator*(loose a, loose b) noexcept { return loose(a.value_ * b.value_); }
    friend constexpr loose operator*(loose a, T k) noexcept { return loose(a.value_ * k); }
    friend constexpr loose operator*(T k, loose a) noexcept { return loose(k * a.value_); }

private:
    T value_;
};

}  // namespace precision
