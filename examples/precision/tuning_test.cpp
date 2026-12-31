#include "tuning.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <utility>
#include <vector>

struct grass_sway : precision::limits {
    static constexpr char name[] = "grass_sway";
    static constexpr char why[] = "草の揺れ。見た目だけで、当たり判定にも保存にも使わない";
    static constexpr float lo = -1.0f;
    static constexpr float hi = 1.0f;
    static constexpr int max_age_frames = 3;
};
struct rope_sag : precision::limits {
    static constexpr char name[] = "rope_sag";
    static constexpr char why[] = "縄のたるみ。つなぎ目がずれて見えるので、誤差に上限を置く";
    static constexpr float lo = -1.0f;
    static constexpr float hi = 1.0f;
    static constexpr precision::level coarsest = precision::level::medium;
    static constexpr float max_error = 0.002f;
};

// アルゴリズム。粗さのことは何も書かない。
constexpr auto sway = [](auto math, float phase, float wind) { return math.sin(phase) * wind + 0.25f * math.sin(phase * 2.7f); };

int failed = 0;
void expect(bool ok, const char* what) { if (!ok) ++failed; std::printf("%s %s\n", ok ? "ok  " : "失敗", what); }

int main(int argc, char**) {
    using namespace precision;
    constexpr std::size_t n = 100000;
    std::vector<float> phase(n), wind(n);
    for (std::size_t i = 0; i < n; ++i) { phase[i] = float(i) * 0.001f - 50.0f; wind[i] = 0.5f; }
    std::vector<loose<float, grass_sway>> out(n, loose<float, grass_sway>(9.0f));

    expect(set("gras_sway", {level::low, 1}) == result::unknown_name, "名前の打ち間違いを断る");
    expect(set("grass_sway", {level::low, 5}) == result::beyond_limit, "許した古さを超える設定を断る");
    expect(set("rope_sag", {level::low, 1}) == result::beyond_limit, "許した粗さを超える設定を断る");
    expect(set("rope_sag", {level::medium, 1}) == result::applied, "上限までは通す");
    expect(worst_error<rope_sag>(rope_sag::coarsest, n, sway, phase.data(), wind.data()) <= rope_sag::max_error, "上限の粗さで、誤差が max_error 以下");

    bool inside = true;
    for (const float x : {1e9f, -1e30f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()}) {
        const float v = loose<float, grass_sway>(sway(fast_math<true>{}, x, 0.5f)).settle();
        inside = inside && v >= -1.0f && v <= 1.0f;
    }
    expect(inside, "極端な入力でも、範囲の外へ出さない");

    expect(set("grass_sway", {level::exact, 4}) == result::applied, "4 フレームに 1 回にする");
    run(0, buffer::fresh, out.data(), n, sway, phase.data(), wind.data());
    bool all = true;
    for (const auto& v : out) all = all && v.settle() < 1.0f;
    expect(all, "新しい置き場は、間引かずに全部計算する");
    for (auto& v : out) v = loose<float, grass_sway>(9.0f);
    std::size_t before = n;
    bool even = true;
    for (std::uint64_t f = 1; f <= 4; ++f) {
        run(f, buffer::kept, out.data(), n, sway, phase.data(), wind.data());
        std::size_t left = 0;
        for (const auto& v : out) left += v.settle() == 1.0f;
        even = even && before - left <= n / 4 + chunk;
        before = left;
    }
    expect(before == 0, "4 フレームで全部が新しくなる");
    expect(even, "1 フレームの仕事は約 1/4 にそろう");

    if (argc > 1) {
        for (const auto& [l, label] : {std::pair{level::exact, "exact "}, std::pair{level::medium, "medium"}, std::pair{level::low, "low   "}}) {
            for (int every : {1, 4}) {
                (void)set("grass_sway", {l, every});
                double best = 1e9;
                for (int r = 0; r < 40; ++r) {
                    const auto t = std::chrono::steady_clock::now();
                    for (std::uint64_t f = 0; f < 4; ++f) run(f, buffer::kept, out.data(), n, sway, phase.data(), wind.data());
                    best = std::min(best, std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t).count() / 4 / n);
                }
                std::printf("%s every=%d  %.2f ns/個  誤差 %.4f\n", label, every, best, worst_error<grass_sway>(l, n, sway, phase.data(), wind.data()));
            }
        }
    }
    return failed;
}
