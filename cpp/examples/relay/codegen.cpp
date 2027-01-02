// Domain: cpp-coding-rules
// §C5.10 の見本。つなぎ方ごとの生成コードを見比べるための翻訳単位で、リンクも実行もしない
// (段の本体は、わざとここに置かない)。 見方と結果は README.md にある。
#include <array>
#include <cstdint>
#include <expected>
#include <utility>

namespace relay_codegen {

enum class StepError : std::uint8_t { kEmpty, kRange, kState };

template <class T>
using Step = std::expected<T, StepError>;

// 1. 小さい値。段の本体は、ほかの翻訳単位にある。
Step<int> read_level(int id) noexcept;
Step<int> add_bonus(int level) noexcept;
Step<int> clamp_level(int level) noexcept;

Step<int> small_chained(int id) noexcept {
    return read_level(id).and_then(add_bonus).and_then(clamp_level);
}

Step<int> small_relayed(int id) noexcept {
    const auto level = read_level(id);
    if (!level) return std::unexpected(level.error());
    const auto raised = add_bonus(*level);
    if (!raised) return std::unexpected(raised.error());
    return clamp_level(*raised);
}

// 2. 256 バイトの値。途中の段は、値を変えないか、その場で変える。
struct Frame {
    std::array<float, 64> samples;
};
Step<Frame> load(int id) noexcept;
Step<Frame> load_backup(StepError error) noexcept;
StepError note(StepError error) noexcept;
bool is_valid(const Frame& frame) noexcept;
void scale(Frame& frame) noexcept;

Step<Frame> large_chained(int id) noexcept {
    return load(id)
        .or_else(load_backup)
        .transform_error(note)
        .and_then([](Frame&& frame) noexcept -> Step<Frame> {
            if (!is_valid(frame)) return std::unexpected(StepError::kState);
            return std::move(frame);
        })
        .transform([](Frame&& frame) noexcept {
            scale(frame);
            return std::move(frame);
        });
}

Step<Frame> large_relayed(int id) noexcept {
    auto frame = load(id);
    if (!frame) frame = load_backup(frame.error());
    if (!frame) return std::unexpected(note(frame.error()));
    if (!is_valid(*frame)) return std::unexpected(StepError::kState);
    scale(*frame);
    return frame;
}

// 3. 借りた expected から読むだけの処理。
bool borrowed_chained(const Step<Frame>& input) noexcept {
    return input.transform_error(note).transform(is_valid).value_or(false);
}

bool borrowed_relayed(const Step<Frame>& input) noexcept {
    if (!input) {
        static_cast<void>(note(input.error()));
        return false;
    }
    return is_valid(*input);
}

} // namespace relay_codegen
