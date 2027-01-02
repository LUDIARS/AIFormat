// Domain: cpp-coding-rules
// §C5.10
// の見本。同じ処理を「連ねる書き方」と「関数型のリレー」で書き、結果が同じことと、値が移った回数を確かめる。
// 食い違えば 1 で終わる。作り方と、見た結果は README.md にある。
#include <array>
#include <concepts>
#include <cstdint>
#include <cstdio>
#include <expected>
#include <utility>

namespace {

enum class LoadError : std::uint8_t { kMissing, kBroken };

// 写した回数と移した回数を数える、大きめの値。
class Frame {
public:
    explicit Frame(float first) noexcept { samples_[0] = first; }
    Frame(const Frame& other) noexcept : samples_(other.samples_) { ++copies; }
    Frame(Frame&& other) noexcept : samples_(other.samples_) { ++moves; }
    Frame& operator=(const Frame& other) noexcept {
        samples_ = other.samples_;
        ++copies;
        return *this;
    }
    Frame& operator=(Frame&& other) noexcept {
        samples_ = other.samples_;
        ++moves;
        return *this;
    }
    ~Frame() = default;

    [[nodiscard]] float first() const noexcept { return samples_[0]; }
    void scale(float factor) noexcept { samples_[0] *= factor; }

    static inline int copies = 0;
    static inline int moves = 0;

private:
    std::array<float, 64> samples_{};
};

using Loaded = std::expected<Frame, LoadError>;

// id が 0 なら無い。負なら中身が壊れている。
[[nodiscard]] Loaded load(int id) noexcept {
    if (id == 0) return std::unexpected(LoadError::kMissing);
    return Loaded(std::in_place, static_cast<float>(id));
}

[[nodiscard]] Loaded load_backup(LoadError) noexcept { return Loaded(std::in_place, 1.0F); }

[[nodiscard]] bool is_valid(const Frame& frame) noexcept { return frame.first() > 0.0F; }

// 連ねる書き方。段ごとに別の expected が作られ、変えない段も値を運ぶ。値は &&
// で受け、できるだけ写さないようにしてある。
[[nodiscard]] Loaded prepare_chained(int id) noexcept {
    return load(id)
        .or_else(load_backup)
        .and_then([](Frame&& frame) noexcept -> Loaded {
            if (!is_valid(frame)) return std::unexpected(LoadError::kBroken);
            return std::move(frame);
        })
        .transform([](Frame&& frame) noexcept {
            frame.scale(2.0F);
            return std::move(frame);
        });
}

// 関数型のリレー。値の持ち主は frame だけで、段は借りて使う。
[[nodiscard]] Loaded prepare_relayed(int id) noexcept {
    auto frame = load(id);
    if (!frame) frame = load_backup(frame.error());
    if (!frame) return frame;
    if (!is_valid(*frame)) return std::unexpected(LoadError::kBroken);
    frame->scale(2.0F);
    return frame;
}

struct Count {
    int copies;
    int moves;
};

template <std::invocable<int> Prepare>
[[nodiscard]] Count count(const char* name, int id, Prepare prepare) noexcept {
    Frame::copies = 0;
    Frame::moves = 0;
    const auto result = prepare(id);
    const Count counted{.copies = Frame::copies, .moves = Frame::moves};
    std::printf("%-8s id=%2d ok=%d copies=%d moves=%d\n", name, id, result.has_value() ? 1 : 0,
                counted.copies, counted.moves);
    return counted;
}

[[nodiscard]] bool same(const Loaded& a, const Loaded& b) noexcept {
    if (a.has_value() != b.has_value()) return false;
    return a ? a->first() == b->first() : a.error() == b.error();
}

} // namespace

int main() {
    bool good = true;
    for (const int id : {3, 0, -3}) {
        good = good && same(prepare_chained(id), prepare_relayed(id));
        const Count chained = count("chained", id, prepare_chained);
        const Count relayed = count("relayed", id, prepare_relayed);
        good = good && relayed.copies == 0 && relayed.moves <= chained.moves;
    }
    std::puts(good ? "ok" : "mismatch");
    return good ? 0 : 1;
}
