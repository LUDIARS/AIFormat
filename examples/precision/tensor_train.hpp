// 相関と観測 (FORMAT_PRECISION.md §5)。C++17。各リポへ写して使う。
// 値の表 [塊][塊の中の位置][時刻] を、3 つの小さな表の積 (テンソルトレイン) で持つ。
// 時刻を観測すると 1 つの行列に縮み、見えている塊だけを展開する。
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

namespace correlation {

namespace detail {

// 対称行列 a (n×n) の固有値と固有ベクトル (Jacobi 法)。v の列が固有ベクトル。大きい順に並べる。
inline std::vector<double> eigen(std::vector<double> a, std::size_t n, std::vector<double>& v) {
    v.assign(n * n, 0.0);
    for (std::size_t i = 0; i < n; ++i) v[i * n + i] = 1.0;
    for (int sweep = 0; sweep < 40; ++sweep) {
        double off = 0.0, all = 0.0;
        for (std::size_t i = 0; i < n; ++i)
            for (std::size_t j = 0; j < n; ++j) {
                const double square = a[i * n + j] * a[i * n + j];
                all += square;
                if (i != j) off += square;
            }
        if (off <= 1e-24 * all) break;
        for (std::size_t p = 0; p + 1 < n; ++p)
            for (std::size_t q = p + 1; q < n; ++q) {
                const double apq = a[p * n + q];
                if (apq == 0.0) continue;
                const double h = (a[q * n + q] - a[p * n + p]) / (2.0 * apq);
                const double t = (h >= 0.0 ? 1.0 : -1.0) / (std::fabs(h) + std::sqrt(h * h + 1.0));
                const double c = 1.0 / std::sqrt(t * t + 1.0), s = t * c;
                for (std::size_t k = 0; k < n; ++k) {
                    const double x = a[p * n + k], y = a[q * n + k];
                    a[p * n + k] = c * x - s * y;
                    a[q * n + k] = s * x + c * y;
                }
                for (std::size_t k = 0; k < n; ++k) {
                    const double x = a[k * n + p], y = a[k * n + q];
                    a[k * n + p] = c * x - s * y;
                    a[k * n + q] = s * x + c * y;
                    const double vx = v[k * n + p], vy = v[k * n + q];
                    v[k * n + p] = c * vx - s * vy;
                    v[k * n + q] = s * vx + c * vy;
                }
            }
    }
    std::vector<std::size_t> order(n);
    for (std::size_t i = 0; i < n; ++i) order[i] = i;
    std::sort(order.begin(), order.end(), [&](std::size_t x, std::size_t y) { return a[x * n + x] > a[y * n + y]; });
    std::vector<double> w(n), sorted(n * n);
    for (std::size_t j = 0; j < n; ++j) {
        w[j] = std::max(0.0, a[order[j] * n + order[j]]);
        for (std::size_t i = 0; i < n; ++i) sorted[i * n + j] = v[i * n + order[j]];
    }
    v.swap(sorted);
    return w;
}

// m (rows×cols) = u (rows×r) * rest (r×cols)。捨てる二乗和が budget 以下になる、一番小さい r を返す。
// 行と列の短いほうだけで固有値を求めるので、作業メモリは短いほうの 2 乗で済む。
inline std::size_t split(const std::vector<double>& m, std::size_t rows, double budget, std::size_t max_rank,
                         std::vector<double>& u, std::vector<double>& rest) {
    const std::size_t cols = m.size() / rows, n = std::min(rows, cols);
    std::vector<double> gram(n * n, 0.0), v;
    if (rows <= cols) {
        for (std::size_t i = 0; i < n; ++i)
            for (std::size_t j = i; j < n; ++j) {
                double s = 0.0;
                for (std::size_t k = 0; k < cols; ++k) s += m[i * cols + k] * m[j * cols + k];
                gram[i * n + j] = gram[j * n + i] = s;
            }
    } else {
        for (std::size_t k = 0; k < rows; ++k)
            for (std::size_t i = 0; i < n; ++i)
                for (std::size_t j = 0; j < n; ++j) gram[i * n + j] += m[k * cols + i] * m[k * cols + j];
    }
    const std::vector<double> w = eigen(gram, n, v);
    std::size_t r = n;
    for (double lost = 0.0; r > 1 && lost + w[r - 1] <= budget; --r) lost += w[r - 1];
    r = std::max<std::size_t>(1, std::min(r, max_rank));
    while (r > 1 && w[r - 1] <= 1e-28 * w[0]) --r;
    u.assign(rows * r, 0.0);
    rest.assign(r * cols, 0.0);
    if (rows <= cols) {
        for (std::size_t i = 0; i < rows; ++i)
            for (std::size_t j = 0; j < r; ++j) {
                u[i * r + j] = v[i * n + j];
                for (std::size_t k = 0; k < cols; ++k) rest[j * cols + k] += v[i * n + j] * m[i * cols + k];
            }
    } else {
        for (std::size_t j = 0; j < r; ++j) {
            const double size = std::sqrt(w[j]), inverse = size > 0.0 ? 1.0 / size : 0.0;
            for (std::size_t k = 0; k < cols; ++k) rest[j * cols + k] = size * v[k * n + j];
            for (std::size_t i = 0; i < rows; ++i) {
                double s = 0.0;
                for (std::size_t k = 0; k < cols; ++k) s += m[i * cols + k] * v[k * n + j];
                u[i * r + j] = s * inverse;
            }
        }
    }
    return r;
}

}  // namespace detail

class tensor_train {
public:
    // table は [chunks][cells][times]。rms は、許す誤差の二乗平均の平方根。
    // 重いので、素材を作る時か読み込みの時に 1 回だけ呼ぶ。max_rank に当たると、rms は守られない。
    tensor_train(const std::vector<float>& table, std::size_t chunks, std::size_t cells, std::size_t times, double rms,
                 std::size_t max_rank = 64)
        : chunks_(chunks), cells_(cells), times_(times) {
        const std::vector<double> m(table.begin(), table.end());
        std::vector<double> u, rest, u2, rest2;
        const double budget = rms * rms * static_cast<double>(table.size()) / 2.0;
        r1_ = detail::split(m, chunks, budget, max_rank, u, rest);
        r2_ = detail::split(rest, r1_ * cells, budget, max_rank, u2, rest2);
        head_.assign(u.begin(), u.end());
        body_.assign(r2_ * r1_ * cells, 0.0f);  // [r2][r1][cells]
        for (std::size_t a = 0; a < r1_; ++a)
            for (std::size_t c = 0; c < cells; ++c)
                for (std::size_t b = 0; b < r2_; ++b)
                    body_[(b * r1_ + a) * cells + c] = static_cast<float>(u2[(a * cells + c) * r2_ + b]);
        tail_.assign(rest2.begin(), rest2.end());  // [r2][times]
        seen_.assign(r1_ * cells, 0.0f);
    }

    // 時刻を観測する。フレームに 1 回。time は表の刻みで、間は 3 次でつなぎ、端は先頭へ戻る。
    // rank は使う成分の数。外から減らすと、表を作り直さずに粗く速くなる。
    void observe(double time, std::size_t rank = ~std::size_t{0}) {
        use1_ = std::max<std::size_t>(1, std::min(rank, r1_));
        const std::size_t use2 = std::max<std::size_t>(1, std::min(rank, r2_));
        const double period = static_cast<double>(times_);
        const double at = time - std::floor(time / period) * period;
        const std::size_t t1 = std::min(static_cast<std::size_t>(at), times_ - 1);
        const std::size_t t0 = (t1 + times_ - 1) % times_, t2 = (t1 + 1) % times_, t3 = (t1 + 2) % times_;
        const float f = static_cast<float>(at - static_cast<double>(t1));
        const float w0 = ((2.0f - f) * f - 1.0f) * f * 0.5f, w1 = ((3.0f * f - 5.0f) * f * f + 2.0f) * 0.5f;
        const float w2 = ((4.0f - 3.0f * f) * f + 1.0f) * f * 0.5f, w3 = (f - 1.0f) * f * f * 0.5f;
        std::fill(seen_.begin(), seen_.end(), 0.0f);
        for (std::size_t b = 0; b < use2; ++b) {
            const float* row = &tail_[b * times_];
            const float w = w0 * row[t0] + w1 * row[t1] + w2 * row[t2] + w3 * row[t3];
            const float* in = &body_[b * r1_ * cells_];
            float* out = seen_.data();
            for (std::size_t i = 0; i < use1_ * cells_; ++i) out[i] += w * in[i];
        }
    }

    // 見えている塊だけを、out に cells 個ぶん展開する。observe の後なら、複数のスレッドから呼んでよい。
    void expand(std::size_t chunk, float* out) const {
        const float* h = &head_[chunk * r1_];
        const float* s = seen_.data();
        for (std::size_t c = 0; c < cells_; ++c) out[c] = h[0] * s[c];
        std::size_t a = 1;
        for (; a + 3 < use1_; a += 4) {
            const float *s0 = s + a * cells_, *s1 = s0 + cells_, *s2 = s1 + cells_, *s3 = s2 + cells_;
            for (std::size_t c = 0; c < cells_; ++c)
                out[c] += h[a] * s0[c] + h[a + 1] * s1[c] + h[a + 2] * s2[c] + h[a + 3] * s3[c];
        }
        for (; a < use1_; ++a)
            for (std::size_t c = 0; c < cells_; ++c) out[c] += h[a] * s[a * cells_ + c];
    }

    std::size_t chunks() const noexcept { return chunks_; }
    std::size_t cells() const noexcept { return cells_; }
    std::size_t rank_chunk() const noexcept { return r1_; }
    std::size_t rank_time() const noexcept { return r2_; }
    std::size_t bytes() const noexcept {
        return (head_.size() + body_.size() + tail_.size() + seen_.size()) * sizeof(float);
    }

private:
    std::size_t chunks_, cells_, times_, r1_ = 0, r2_ = 0, use1_ = 1;
    std::vector<float> head_, body_, tail_, seen_;
};

}  // namespace correlation
