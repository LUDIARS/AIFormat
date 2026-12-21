// AIFormat/cpp/include/ludiars/contract.h — LUDIARS の契約マクロの正本 (RULE_CODE_CPP §C5.9)
//
// C++26 の契約 (P2900: pre / post / contract_assert) を、C++23 で書ける形に写したマクロ。
// 言語の契約は MSVC と Praesidium 用の clang 18 でコンパイルできないため、マクロで書いておき、
// 4 toolchain が `__cpp_contracts` を持った時点で機械的に言語の契約へ置き換える (§C5.9 (5))。
//
//   LUDIARS_PRE(cond)     事前条件。関数本体の先頭にまとめて書く          → pre(cond)
//   LUDIARS_POST(cond)    事後条件。戻り値を入れた局所変数の直後に書く    → post(r: cond)
//   LUDIARS_ASSERT(cond)  本体の途中の条件                                → contract_assert(cond)
//
// 評価方式 (P2900 の evaluation semantic) はビルド全体で 1 つ (§C4.10。TU ごとに変えると ODR 違反):
//   LUDIARS_CONTRACT_SEMANTIC=1  enforce        違反時にハンドラを呼び、戻ったら std::abort() (既定)
//   LUDIARS_CONTRACT_SEMANTIC=2  quick_enforce  ハンドラを呼ばず、その場で停止する (ログも出さない)
// ignore と observe は持たない。§C5.8 の検査は Release でも止める必要があるため。
// 値は LudiarsCxxBaseline.cmake の LUDIARS_CXX_CONTRACTS が ludiars_cxx_usage に PUBLIC で付ける。
// ヘッダに既定値は置かない (§C4.10。付いていない TU が混ざると inline 関数の中身が分かれる)。
//
// 同期: 各 C++ リポへは AIFormat/cpp/README.md の手順でコピーする (include/ludiars/contract.h)。
//   コピー先の 1 行目は "// synced-from AIFormat/cpp@<commit>"。中身は書き換えない。
//   1 つのビルドに複数リポのコピーが入っても、版が同じなら同じ定義になる (inline 変数と inline 関数だけで、
//   .cpp を持たない)。版が違えば下の #error で止める。

#ifndef LUDIARS_CONTRACT_H
#define LUDIARS_CONTRACT_H

#define LUDIARS_CONTRACT_VERSION 1

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <source_location>

#if !defined(LUDIARS_CONTRACT_SEMANTIC)
#error "LUDIARS_CONTRACT_SEMANTIC が無い。ludiars_cxx_usage を PUBLIC でリンクする (RULE_CODE_CPP §C4.2 / §C5.9)"
#endif
#if LUDIARS_CONTRACT_SEMANTIC != 1 && LUDIARS_CONTRACT_SEMANTIC != 2
#error "LUDIARS_CONTRACT_SEMANTIC は 1 (enforce) か 2 (quick_enforce)。RULE_CODE_CPP §C5.9"
#endif

namespace ludiars::contract {

// P2900 の std::contracts::assertion_kind に合わせる。
enum class Kind : unsigned char { pre, post, assertion };

[[nodiscard]] constexpr const char* to_string(Kind kind) noexcept {
    switch (kind) {
        case Kind::pre: return "pre";
        case Kind::post: return "post";
        case Kind::assertion: return "assert";
    }
    return "?";
}

// P2900 の std::contracts::contract_violation に当たる。ハンドラに参照で渡し、保持させない。
struct Violation {
    Kind kind;
    const char* comment;  // 条件式の字面 (#cond)
    std::source_location location;
};

// ハンドラは noexcept (§C5.3)。戻ったら enforce は std::abort() する。
using Handler = void (*)(const Violation&) noexcept;

inline void default_handler(const Violation& v) noexcept {
    // 標準エラーだけに出す。ロガーを使わないのは、ロガー自身の契約違反で再帰しないため。
    std::fprintf(stderr, "contract violation (%s): %s at %s:%u in %s\n", to_string(v.kind), v.comment,
                 v.location.file_name(), static_cast<unsigned>(v.location.line()), v.location.function_name());
    std::fflush(stderr);
}

namespace detail {
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): ハンドラの差し替え口。P2900 の置換可能な handle_contract_violation に当たる (§C5.9)
inline std::atomic<Handler> handler{&default_handler};
}  // namespace detail

// ホストが起動直後 (スレッドを起こす前) に 1 回だけ呼ぶ。nullptr は既定に戻す。前のハンドラを返す。
inline Handler set_handler(Handler h) noexcept {
    return detail::handler.exchange(h != nullptr ? h : &default_handler, std::memory_order_acq_rel);
}

namespace detail {
[[noreturn]] inline void fail(Kind kind, const char* comment, std::source_location loc) noexcept {
#if LUDIARS_CONTRACT_SEMANTIC == 1
    const Violation v{kind, comment, loc};
    handler.load(std::memory_order_acquire)(v);
#else
    (void)kind;
    (void)comment;
    (void)loc;
#endif
    std::abort();
}
}  // namespace detail

}  // namespace ludiars::contract

// 条件は副作用を持たない式にする (0 回にも複数回にもなりうる P2900 の扱いに合わせる。§C5.9 (2))。
// constexpr 関数の中でも使える (違反しない限り fail は評価されない。定数評価中の違反はコンパイルエラー)。
#define LUDIARS_CONTRACT_CHECK_(kind, cond)                                                         \
    do {                                                                                            \
        if (!static_cast<bool>(cond)) [[unlikely]] {                                                \
            ::ludiars::contract::detail::fail((kind), #cond, ::std::source_location::current());   \
        }                                                                                           \
    } while (false)

#define LUDIARS_PRE(cond) LUDIARS_CONTRACT_CHECK_(::ludiars::contract::Kind::pre, cond)
#define LUDIARS_POST(cond) LUDIARS_CONTRACT_CHECK_(::ludiars::contract::Kind::post, cond)
#define LUDIARS_ASSERT(cond) LUDIARS_CONTRACT_CHECK_(::ludiars::contract::Kind::assertion, cond)

#else  // LUDIARS_CONTRACT_H が既に定義済み

#if LUDIARS_CONTRACT_VERSION != 1
#error "ludiars/contract.h の版が 1 つのビルドの中で食い違っている。全リポの同期コピーを同じ版に揃える (RULE_CODE_CPP §C5.9)"
#endif

#endif  // LUDIARS_CONTRACT_H
