// Domain: cpp-coding-rules
// §C5.10
// の見本。見えない関数の戻り値がレジスタに載るかを、対象ごとに見比べるための翻訳単位で、リンクも実行もしない。
// ほかの OS の標準ヘッダが無くても --target で見られるように、ヘッダを読み込まない。見方と結果は
// README.md にある。

namespace relay_abi {

struct Plain8 {
    int value;
    unsigned char error;
};

struct Plain16 {
    long long value;
    unsigned char error;
};

struct Plain24 {
    long long first;
    long long second;
    unsigned char error;
};

// std::expected と同じく、コンストラクタを持つ 8 バイトの型。
class Packed8 {
public:
    explicit Packed8(int value) noexcept : value_(value) {}
    [[nodiscard]] int value() const noexcept { return value_; }
    [[nodiscard]] unsigned char error() const noexcept { return error_; }

private:
    int value_;
    unsigned char error_ = 0;
};

Plain8 plain8(int id) noexcept;
Plain16 plain16(int id) noexcept;
Plain24 plain24(int id) noexcept;
Packed8 packed8(int id) noexcept;

int use_plain8(int id) noexcept { return plain8(id).value; }
long long use_plain16(int id) noexcept { return plain16(id).value; }
long long use_plain24(int id) noexcept { return plain24(id).first; }
int use_packed8(int id) noexcept { return packed8(id).value(); }

} // namespace relay_abi
