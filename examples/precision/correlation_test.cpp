// 相関と観測、収束先の採用の試験。g++ -std=c++17 -O3 -mavx2 correlation_test.cpp && ./a.out [--bench]
#include "outcomes.hpp"
#include "tensor_train.hpp"
#include "tuning.hpp"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

int failures = 0;
void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    failures += ok ? 0 : 1;
}

// tuning_test.cpp と同じ式。高いほうの波は 2.7 倍の速さなので、10 周で元に戻る。
constexpr auto sway = [](auto math, float phase, float wind) { return math.sin(phase) * wind + 0.25f * math.sin(phase * 2.7f); };
constexpr std::size_t chunks = 256, cells = 256, count = chunks * cells, times = 512;
constexpr double tau = 6.283185307179586, step = 10.0 * tau / static_cast<double>(times);

struct random_bits {
    std::uint32_t s = 1;
    float operator()() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return static_cast<float>(s >> 8) / 16777216.0f; }
};

struct field { std::vector<float> phase, wind; };

// 16×16 本の塊を 16×16 個。ordered なら波が場所に沿って進み、そうでなければ 1 本ごとにばらばら。
field make(bool ordered) {
    field f{std::vector<float>(count), std::vector<float>(count)};
    random_bits rnd;
    for (std::size_t i = 0; i < count; ++i) {
        const std::size_t c = i / cells, e = i % cells;
        const float x = static_cast<float>((c % 16) * 16 + e % 16), z = static_cast<float>((c / 16) * 16 + e / 16);
        f.phase[i] = ordered ? x * 0.11f + z * 0.07f : rnd() * 6.2831853f;
        f.wind[i] = ordered ? 0.8f : 0.5f + 0.5f * rnd();
    }
    return f;
}

std::vector<float> bake(const field& f, std::size_t n) {
    std::vector<float> t(n * times);
    for (std::size_t i = 0; i < n; ++i)
        for (std::size_t k = 0; k < times; ++k) {
            const double p = static_cast<double>(f.phase[i]) + static_cast<double>(k) * step;
            t[i * times + k] = static_cast<float>(std::sin(p) * static_cast<double>(f.wind[i]) + 0.25 * std::sin(p * 2.7));
        }
    return t;
}

float worst(const field& f, const std::vector<float>& out, double k) {
    double w = 0.0;
    for (std::size_t i = 0; i < out.size(); ++i) {
        const double p = static_cast<double>(f.phase[i]) + k * step;
        const double d = std::fabs(static_cast<double>(out[i]) - (std::sin(p) * static_cast<double>(f.wind[i]) + 0.25 * std::sin(p * 2.7)));
        if (!(d <= w)) w = d;
    }
    return static_cast<float>(w);
}

template <class F>
double best(F f) {
    double b = 1e18;
    for (int i = 0; i < 200; ++i) {
        const auto t = std::chrono::steady_clock::now();
        f();
        const double d = std::chrono::duration<double, std::nano>(std::chrono::steady_clock::now() - t).count();
        b = d < b ? d : b;
    }
    return b;
}

// 段階の決まった明るさ。組み立て時には分からないが、8 通りのどれかに落ち着く。
struct lamp {
    static constexpr char name[] = "lamp";
    static constexpr char why[] = "明るさは設定ファイルの 8 段階から選ぶ";
    static constexpr float gap = 0.04f;
    static constexpr std::size_t capacity = 8;
};
struct two_only : lamp { static constexpr std::size_t capacity = 2; };

float brightness(int level) { return std::pow(static_cast<float>(level + 2) / 9.0f, 2.2f); }

}  // namespace

int main(int argc, char** argv) {
    using correlation::learned;
    const bool bench = argc > 1 && std::strcmp(argv[1], "--bench") == 0;

    const field near_by = make(true);
    correlation::tensor_train wave(bake(near_by, count), chunks, cells, times, 1e-5);
    std::vector<float> out(count);
    const auto all = [&](double k, std::size_t rank) {
        wave.observe(k, rank);
        for (std::size_t c = 0; c < chunks; ++c) wave.expand(c, &out[c * cells]);
    };
    check(wave.rank_chunk() == 4 && wave.rank_time() == 4, "波 2 つの揺れは、4 つの成分に縮む");
    all(37.0, 99);
    const float on_grid = worst(near_by, out, 37.0);
    check(on_grid < 1e-5f, "表の刻みの上では、誤差 1e-5 未満");
    all(-3.37, 99);
    const float between = worst(near_by, out, -3.37);
    check(between < 2e-3f, "刻みの間と負の時刻でも、誤差 0.002 未満");
    all(37.0, 2);
    check(worst(near_by, out, 37.0) < 0.3f, "外から成分を 2 つに減らすと、粗くなるが壊れない");
    std::vector<float> one(cells);
    all(5.5, 99);
    wave.expand(200, one.data());
    check(std::equal(one.begin(), one.end(), out.begin() + 200 * cells), "1 塊だけ展開しても、同じ値");

    const std::size_t n = 16384;
    field loner = make(false);
    loner.phase.resize(n);
    loner.wind.resize(n);
    correlation::tensor_train alone(bake(loner, n), 1, n, times, 1e-5);
    std::vector<float> few(n);
    alone.observe(37.0);
    alone.expand(0, few.data());
    check(alone.rank_time() == 4 && worst(loner, few, 37.0) < 1e-5f, "場所の相関が無くても、時刻の相関だけで 4 つに縮む");

    correlation::tensor_train noise([] {
        std::vector<float> t(16 * 16 * 32);
        random_bits rnd;
        for (float& v : t) v = rnd();
        return t;
    }(), 16, 16, 32, 1e-3);
    check(noise.bytes() > 16 * 16 * 32 * sizeof(float), "乱数は縮まず、表より大きくなる");

    correlation::outcomes<lamp> lamps;
    check(std::strcmp(lamps.name(), "lamp") == 0 && lamps.bytes() == 32, "名前と、使うメモリの上限が分かる");
    check(!lamps.adopt(brightness(0), 0.01f), "覚えるまでは採用しない");
    int computed = 0;
    random_bits rnd;
    bool exact = true;
    for (int i = 0; i < 10000; ++i) {
        const int level = static_cast<int>(rnd() * 8.0f);
        const float rough = brightness(level) + (rnd() - 0.5f) * 0.02f;
        exact = exact && lamps.resolve(rough, 0.01f, [&] { ++computed; return brightness(level); }) == brightness(level);
    }
    check(exact && computed == 8, "粗い値 1 万個が、厳密な計算 8 回だけで全部厳密な値になる");
    check(!lamps.adopt(brightness(3), 0.02f), "誤差が間隔の半分以上なら、採用しない");
    check(!lamps.adopt(std::nanf(""), 0.01f), "NaN は採用しない");
    std::vector<float> patch(64, brightness(5) + 0.004f);
    check(lamps.adopt_all(patch.data(), patch.size(), 0.01f) == brightness(5), "塊の全員が同じなら、1 つに決まる");
    patch[63] = brightness(6);
    check(!lamps.adopt_all(patch.data(), patch.size(), 0.01f), "1 つでも違えば、塊では決めない");
    correlation::outcomes<two_only> small;
    small.learn(0.1f);
    small.learn(0.5f);
    check(small.learn(0.9f) == learned::full && small.full() && small.size() == 2, "上限を超えたら覚えず、そう報告する");
    check(small.resolve(0.9f, 0.01f, [] { return 0.9f; }) == 0.9f, "上限を超えても、答えは厳密");
    check(small.learn(0.51f) == learned::too_close && small.broken() && !small.adopt(0.1f, 0.01f), "間隔の約束が破れたら、採用をやめる");

    if (bench) {
        std::vector<float> phase(count);
        const auto formula = [&](auto math, const field& f, std::vector<float>& to) {
            const float shift = static_cast<float>(37.0 * step);
            for (std::size_t i = 0; i < to.size(); ++i) phase[i] = f.phase[i] + shift;
            const float *p = phase.data(), *w = f.wind.data();
            float* o = to.data();
            for (std::size_t i = 0; i < to.size(); ++i) o[i] = sway(math, p[i], w[i]);
        };
        const auto row = [](const char* what, double ns, std::size_t items, double bytes, float error) {
            std::printf("%-34s %7.3f ns/個 %8.1f KiB  最大誤差 %.6f\n", what, ns / static_cast<double>(items), bytes / 1024.0, static_cast<double>(error));
        };
        const auto group = [&](const field& f, std::vector<float>& to) {
            const double in = static_cast<double>(to.size()) * 8.0;
            double t = best([&] { formula(precision::exact_math{}, f, to); });
            row("  厳密", t, to.size(), in, worst(f, to, 37.0));
            t = best([&] { formula(precision::fast_math<true>{}, f, to); });
            row("  近似 medium", t, to.size(), in, worst(f, to, 37.0));
            t = best([&] { formula(precision::fast_math<false>{}, f, to); });
            row("  近似 low", t, to.size(), in, worst(f, to, 37.0));
        };
        std::printf("\n近い草は似て揺れる (65,536 本)\n");
        group(near_by, out);
        double t = best([&] { all(37.5, 99); });
        row("  相関 (刻みの間)", t, count, static_cast<double>(wave.bytes()), worst(near_by, out, 37.5));
        t = best([&] { all(37.0, 99); });
        row("  相関 (刻みの上)", t, count, static_cast<double>(wave.bytes()), worst(near_by, out, 37.0));
        t = best([&] { wave.observe(37.0); for (std::size_t c = 0; c < chunks; c += 10) wave.expand(c, &out[c * cells]); });
        std::printf("  見えている 1 割だけ: %.1f us\n", t / 1e3);
        std::printf("1 本ごとにばらばら (16,384 本)\n");
        group(loner, few);
        t = best([&] { alone.observe(37.0); alone.expand(0, few.data()); });
        row("  相関 (時刻だけ)", t, n, static_cast<double>(alone.bytes()), worst(loner, few, 37.0));

        std::vector<float> rough(count), fixed(count);
        std::vector<int> level(count);
        for (std::size_t i = 0; i < count; ++i) { level[i] = static_cast<int>(i / 1000 % 8); rough[i] = brightness(level[i]) + (rnd() - 0.5f) * 0.02f; }
        t = best([&] { for (std::size_t i = 0; i < count; ++i) fixed[i] = brightness(level[i]); });
        std::printf("収束先の採用 (粗い値はもうある)\n  毎回 pow        %.3f ns/個\n", t / static_cast<double>(count));
        t = best([&] { for (std::size_t i = 0; i < count; ++i) fixed[i] = lamps.resolve(rough[i], 0.01f, [&] { return brightness(level[i]); }); });
        std::printf("  1 個ずつ採用    %.3f ns/個\n", t / static_cast<double>(count));
        t = best([&] {
            for (std::size_t c = 0; c < count; c += 64) {
                if (const auto v = lamps.adopt_all(&rough[c], 64, 0.01f)) { std::fill_n(&fixed[c], 64, *v); continue; }
                for (std::size_t i = c; i < c + 64; ++i) fixed[i] = lamps.resolve(rough[i], 0.01f, [&] { return brightness(level[i]); });
            }
        });
        bool same = true;
        for (std::size_t i = 0; i < count; ++i) same = same && fixed[i] == brightness(level[i]);
        std::printf("  64 個の塊で採用 %.3f ns/個 (全部厳密と一致: %s)\n", t / static_cast<double>(count), same ? "はい" : "いいえ");
    }
    return failures == 0 ? 0 : 1;
}
