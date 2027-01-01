// 収束先の採用 (FORMAT_PRECISION.md §6)。C++17。各リポへ写して使う。
// 組み立て時には決まらない (constexpr にできない) が、実行すれば有限個のどれかに落ち着く値に使う。
// 粗い値で「どれに落ち着くか」だけを見分け、答えには、覚えておいた厳密な値を使う。
#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <optional>

namespace correlation {

enum class learned { added, known, full, too_close };

// Tag は name・why・gap・capacity を持つ。
//   gap:      違う収束先どうしは、少なくともこれだけ離れている、という約束
//   capacity: 覚える個数の上限。メモリは capacity * sizeof(float) で決まる
template <class Tag>
class outcomes {
    static_assert(Tag::gap > 0.0f, "収束先どうしの間隔を書く");
    static_assert(Tag::capacity > 0, "覚える個数の上限を書く");
    static_assert(Tag::why[0] != '\0', "有限個に落ち着く理由を書く");

public:
    // 厳密に計算した値を覚える。満杯なら覚えない。間隔の約束が破れていたら too_close を返す。
    learned learn(float exact) noexcept {
        for (std::size_t i = 0; i < size_; ++i) {
            if (values_[i] == exact) return learned::known;
            if (!(std::fabs(values_[i] - exact) >= Tag::gap)) { broken_ = true; return learned::too_close; }
        }
        if (!std::isfinite(exact)) { broken_ = true; return learned::too_close; }
        if (size_ == Tag::capacity) { full_ = true; return learned::full; }
        values_[size_++] = exact;
        return learned::added;
    }

    // approx と本当の値の差が error 以下のとき、収束先が 1 つに決まれば厳密な値を返す。
    // error * 2 < gap なら、まだ覚えていない値と取り違えることも無い。
    std::optional<float> adopt(float approx, float error) const noexcept {
        if (!usable(error)) return std::nullopt;
        for (std::size_t i = 0; i < size_; ++i)
            if (std::fabs(approx - values_[i]) <= error) return values_[i];
        return std::nullopt;
    }

    // 塊の全員が同じ収束先なら、その 1 つを返す。先頭で候補を決め、残りは確かめるだけにする。
    std::optional<float> adopt_all(const float* approx, std::size_t n, float error) const noexcept {
        if (n == 0) return std::nullopt;
        const std::optional<float> first = adopt(approx[0], error);
        if (!first) return std::nullopt;
        const float value = *first;
        int outside = 0;
        for (std::size_t i = 0; i < n; ++i) outside += !(std::fabs(approx[i] - value) <= error);
        return outside == 0 ? first : std::nullopt;
    }

    // 決まればそれを、決まらなければ exact() で計算して覚える。どちらでも厳密な値になる。
    template <class Exact>
    float resolve(float approx, float error, Exact exact) {
        if (const std::optional<float> hit = adopt(approx, error)) return *hit;
        const float value = exact();
        learn(value);
        return value;
    }

    std::size_t size() const noexcept { return size_; }
    bool full() const noexcept { return full_; }      // 上限を超えた。この値は「有限個に落ち着く」と言えない
    bool broken() const noexcept { return broken_; }  // 間隔の約束が破れた。以後は採用しない
    static constexpr const char* name() noexcept { return Tag::name; }
    static constexpr std::size_t bytes() noexcept { return Tag::capacity * sizeof(float); }

private:
    bool usable(float error) const noexcept { return !broken_ && error >= 0.0f && error * 2.0f < Tag::gap; }

    std::array<float, Tag::capacity> values_{};
    std::size_t size_ = 0;
    bool full_ = false, broken_ = false;
};

}  // namespace correlation
