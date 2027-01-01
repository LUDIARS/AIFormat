// 粗さを外から渡す仕組み (FORMAT_PRECISION.md §4)。C++17。各リポへ写して使う。
// アルゴリズムは「1 個分の式」だけを書く。粗さを変えても、式の側は変えない。
#pragma once

#include "loose.hpp"

#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>

namespace precision {

enum class level : std::uint8_t { exact, medium, low };

// Tag はこれを継ぐ。どこまで粗くしてよいかの上限で、外からは超えられない。
struct limits {
    static constexpr level coarsest = level::low;
    static constexpr int max_age_frames = 0;
    static constexpr float max_error = std::numeric_limits<float>::infinity();
};

// ---- 式の中で使う演算。段階ごとに中身だけが違う -------------------------

struct exact_math {
    float sin(float x) const noexcept { return std::sin(x); }
};

template <bool Refine>
struct fast_math {
    float sin(float x) const noexcept {
        // 分岐を書かない。1 つでもあると SIMD にならず、厳密な計算より遅くなりうる。
        // 1.5 * 2^23 を足して引くと、一番近い整数に丸まる (-ffast-math では消えるので使わない)。
        // |x| が大きすぎると外れた値や NaN になるが、settle() が範囲に収める。
        constexpr float round = 12582912.0f;
        const float r = x - 6.283185307f * ((x * 0.159154943f + round) - round);
        const float y = 1.273239545f * r - 0.405284735f * r * std::fabs(r);
        if constexpr (Refine) return 0.225f * (y * std::fabs(y) - y) + y;
        else return y;
    }
};

// ---- 外から渡す設定 -----------------------------------------------------

struct setting {
    level math = level::exact;
    int every = 1;  // 何フレームに 1 回計算するか
};

enum class result { applied, unknown_name, beyond_limit };

class knob {
public:
    knob(const char* name, level coarsest, int max_age) noexcept
        : name_(name), coarsest_(coarsest), max_age_(max_age), next_(head()) { head() = this; }
    knob(const knob&) = delete;
    knob& operator=(const knob&) = delete;

    setting get() const noexcept {
        const std::uint32_t bits = bits_.load(std::memory_order_relaxed);
        return {static_cast<level>(bits & 0xffu), static_cast<int>(bits >> 8)};
    }

    // 上限を超える設定は、丸めずに断る。
    result set(setting s) noexcept {
        if (s.math > coarsest_ || s.every < 1 || s.every - 1 > max_age_) return result::beyond_limit;
        bits_.store(static_cast<std::uint32_t>(s.math) | static_cast<std::uint32_t>(s.every) << 8, std::memory_order_relaxed);
        return result::applied;
    }

    static knob* find(std::string_view name) noexcept {
        for (knob* k = head(); k != nullptr; k = k->next_)
            if (name == k->name_) return k;
        return nullptr;
    }

private:
    static knob*& head() noexcept { static knob* first = nullptr; return first; }

    const char* name_;
    level coarsest_;
    int max_age_;
    knob* next_;
    std::atomic<std::uint32_t> bits_{1u << 8};  // exact、毎フレーム
};

template <class Tag>
inline knob knob_of{Tag::name, Tag::coarsest, Tag::max_age_frames};

// 設定ファイル、起動の引数、調整ツールから呼ぶ。
inline result set(std::string_view name, setting s) noexcept {
    knob* k = knob::find(name);
    return k == nullptr ? result::unknown_name : k->set(s);
}

// ---- 実行 ---------------------------------------------------------------

enum class buffer { fresh, kept };  // kept: 前のフレームの結果が、同じ並びで残っている

namespace detail {
template <class Tag, class Math, class Kernel, class... In>
void fill(loose<float, Tag>* out, std::size_t first, std::size_t last, Kernel kernel, const In*... in) {
    for (std::size_t i = first; i < last; ++i) out[i] = loose<float, Tag>(kernel(Math{}, in[i]...));
}
template <class Tag, class Kernel, class... In>
void fill_at(level l, loose<float, Tag>* out, std::size_t first, std::size_t last, Kernel kernel, const In*... in) {
    switch (l) {
        case level::exact: fill<Tag, exact_math>(out, first, last, kernel, in...); break;
        case level::medium: fill<Tag, fast_math<true>>(out, first, last, kernel, in...); break;
        case level::low: fill<Tag, fast_math<false>>(out, first, last, kernel, in...); break;
    }
}
}  // namespace detail

inline constexpr std::size_t chunk = 1024;

// kernel(math, 入力...) を n 個に適用する。設定は呼び出しごとに 1 回だけ読む。
// 間引くときは、塊ごとに計算するフレームをずらし、負荷をならす。
template <class Tag, class Kernel, class... In>
void run(std::uint64_t frame, buffer state, loose<float, Tag>* out, std::size_t n, Kernel kernel, const In*... in) {
    const setting s = knob_of<Tag>.get();
    const std::uint64_t every = state == buffer::fresh ? 1u : static_cast<std::uint64_t>(s.every);
    for (std::size_t first = 0, c = 0; first < n; first += chunk, ++c) {
        if ((frame + c) % every != 0) continue;
        detail::fill_at(s.math, out, first, first + chunk < n ? first + chunk : n, kernel, in...);
    }
}

// 厳密な計算との差の最大。Tag::max_error を守るかを、試験で確かめる。NaN が出たら無限大を返す。
template <class Tag, class Kernel, class... In>
float worst_error(level l, std::size_t n, Kernel kernel, const In*... in) {
    (void)knob_of<Tag>.get();
    float worst = 0.0f;
    for (std::size_t i = 0; i < n; ++i) {
        loose<float, Tag> a(0.0f), b(0.0f);
        detail::fill_at(level::exact, &a, 0, 1, kernel, (in + i)...);
        detail::fill_at(l, &b, 0, 1, kernel, (in + i)...);
        const float d = std::fabs(a.settle() - b.settle());
        if (!(d <= worst)) worst = d == d ? d : std::numeric_limits<float>::infinity();
    }
    return worst;
}

}  // namespace precision
