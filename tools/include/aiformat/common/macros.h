#pragma once

// aiformat の共通マクロ (RULE_CODE_CPP §C8.2 の共通マクロ表に当たるもの)。
//
// | マクロ                   | 用途                               | 規約  |
// |--------------------------|------------------------------------|-------|
// | AIFORMAT_EXPECTS         | Release でも残る契約チェック       | §C5.8 |
// | AIFORMAT_LIFETIMEBOUND   | ビューを返す関数の引数の寿命注釈   | §C6.5 |

namespace aiformat::common::detail {

// 契約違反を共有ロガーに書いてから abort する。戻らない。
[[noreturn]] void contract_violation(const char* condition, const char* file, int line) noexcept;

} // namespace aiformat::common::detail

// 呼び出し側の誤り (前提の破れ) を fail-fast で止める。回復できる失敗には Expected を使う。
#define AIFORMAT_EXPECTS(condition)     \
    ((condition) ? static_cast<void>(0) \
                 : ::aiformat::common::detail::contract_violation(#condition, __FILE__, __LINE__))

// 引数の寿命が戻り値のビューより長いことを呼び出し側に求める。対応しないコンパイラでは空になる。
#if defined(__clang__)
#define AIFORMAT_LIFETIMEBOUND [[clang::lifetimebound]]
#elif defined(_MSC_VER)
#define AIFORMAT_LIFETIMEBOUND [[msvc::lifetimebound]]
#else
#define AIFORMAT_LIFETIMEBOUND
#endif
