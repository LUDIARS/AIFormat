#pragma once

#include "aiformat/common/error.h"

#include <concepts>
#include <exception>
#include <functional>
#include <new>
#include <type_traits>
#include <utility>

namespace aiformat::common {

// noexcept の境界 (§C5.2 / §C5.3) の本体を実行し、漏れてきた例外を Expected の失敗に変える。
//
// 外部由来の入力を読む公開入口は、本体をこの関数に渡して `noexcept` にする。catch (...)
// を置くのはここ 1 箇所だけ。 例外の what() は文言に写さない
// (ファイルのパスや入力の一部を含み得る。§14)。
template <class Code, std::invocable Body>
    requires std::constructible_from<std::invoke_result_t<Body>, Unexpected<Failure<Code>>>
[[nodiscard]] std::invoke_result_t<Body> guard_boundary(Code internal_code, Body&& body) noexcept {
    try {
        return std::invoke(std::forward<Body>(body));
    } catch (const std::bad_alloc&) {
        return Unexpected(Failure<Code>{.code = internal_code, .message = "Out of memory."});
    } catch (const std::exception&) {
        return Unexpected(
            Failure<Code>{.code = internal_code, .message = "Unexpected internal failure."});
    } catch (...) {
        return Unexpected(
            Failure<Code>{.code = internal_code, .message = "Unexpected internal failure."});
    }
}

} // namespace aiformat::common
