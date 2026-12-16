#pragma once

#include "aiformat/common/macros.h"

#include <concepts>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>

// 回復できる失敗を戻り値で返すための型 (RULE_CODE_CPP §C5.1)。
//
// std::expected (C++23) の API の部分集合だけを持つ自前の最小実装。std::expected
// に無いメンバは足さない。 規約の採否表で std::expected が「未確認」の間は、C++23 でも alias
// にせずこの実装を使う。
// - 値の取り出しは operator* / operator-> だけ (例外を投げる value() は持たない)。
// - 値の無い Expected への operator*、値のある Expected への error() は契約違反で、fail-fast
// で止まる
//   (std::expected では未定義動作)。先に has_value() か operator bool で確かめる。

namespace aiformat::common {

template <class E>
class Unexpected {
public:
    constexpr explicit Unexpected(E error) : error_(std::move(error)) {}

    [[nodiscard]] constexpr const E& error() const& noexcept { return error_; }
    [[nodiscard]] constexpr E& error() & noexcept { return error_; }
    [[nodiscard]] constexpr E&& error() && noexcept { return std::move(error_); }

private:
    E error_;
};

template <class E>
Unexpected(E) -> Unexpected<E>;

namespace detail {

template <class T>
inline constexpr bool kIsUnexpected = false;
template <class E>
inline constexpr bool kIsUnexpected<Unexpected<E>> = true;

} // namespace detail

template <class T, class E>
class [[nodiscard]] Expected {
public:
    template <class U = T>
        requires(std::constructible_from<T, U> && !std::same_as<std::remove_cvref_t<U>, Expected> &&
                 !detail::kIsUnexpected<std::remove_cvref_t<U>>)
    // 値からの暗黙変換は std::expected と同じ (return value; と書けるようにする)。
    constexpr explicit(!std::is_convertible_v<U, T>) Expected(U&& value)
        : state_(std::in_place_index<0>, std::forward<U>(value)) {}

    template <class G>
        requires std::constructible_from<E, const G&>
    constexpr explicit(!std::is_convertible_v<const G&, E>) Expected(const Unexpected<G>& error)
        : state_(std::in_place_index<1>, error.error()) {}

    template <class G>
        requires std::constructible_from<E, G>
    constexpr explicit(!std::is_convertible_v<G, E>) Expected(Unexpected<G>&& error)
        : state_(std::in_place_index<1>, std::move(error).error()) {}

    [[nodiscard]] constexpr bool has_value() const noexcept { return state_.index() == 0; }
    constexpr explicit operator bool() const noexcept { return has_value(); }

    // 取り出しは get_if の結果そのものを確かめる (has_value() の再確認より強く、variant
    // が値を失った状態も止める)。
    [[nodiscard]] constexpr const T& operator*() const& noexcept {
        const T* value = std::get_if<0>(&state_);
        AIFORMAT_EXPECTS(value != nullptr);
        return *value;
    }
    [[nodiscard]] constexpr T& operator*() & noexcept {
        T* value = std::get_if<0>(&state_);
        AIFORMAT_EXPECTS(value != nullptr);
        return *value;
    }
    [[nodiscard]] constexpr T&& operator*() && noexcept {
        T* value = std::get_if<0>(&state_);
        AIFORMAT_EXPECTS(value != nullptr);
        return std::move(*value);
    }
    [[nodiscard]] constexpr const T* operator->() const noexcept {
        const T* value = std::get_if<0>(&state_);
        AIFORMAT_EXPECTS(value != nullptr);
        return value;
    }
    [[nodiscard]] constexpr T* operator->() noexcept {
        T* value = std::get_if<0>(&state_);
        AIFORMAT_EXPECTS(value != nullptr);
        return value;
    }

    [[nodiscard]] constexpr const E& error() const& noexcept {
        const E* failure = std::get_if<1>(&state_);
        AIFORMAT_EXPECTS(failure != nullptr);
        return *failure;
    }
    [[nodiscard]] constexpr E& error() & noexcept {
        E* failure = std::get_if<1>(&state_);
        AIFORMAT_EXPECTS(failure != nullptr);
        return *failure;
    }
    [[nodiscard]] constexpr E&& error() && noexcept {
        E* failure = std::get_if<1>(&state_);
        AIFORMAT_EXPECTS(failure != nullptr);
        return std::move(*failure);
    }

    template <class U>
        requires(std::copy_constructible<T> && std::convertible_to<U, T>)
    [[nodiscard]] constexpr T value_or(U&& fallback) const& {
        return has_value() ? **this : static_cast<T>(std::forward<U>(fallback));
    }
    template <class U>
        requires(std::move_constructible<T> && std::convertible_to<U, T>)
    [[nodiscard]] constexpr T value_or(U&& fallback) && {
        return has_value() ? std::move(**this) : static_cast<T>(std::forward<U>(fallback));
    }

private:
    std::variant<T, E> state_;
};

// 値を持たない成功 (Expected<void, E>)。
template <class E>
class [[nodiscard]] Expected<void, E> {
public:
    constexpr Expected() noexcept = default;

    template <class G>
        requires std::constructible_from<E, const G&>
    constexpr explicit(!std::is_convertible_v<const G&, E>) Expected(const Unexpected<G>& error)
        : error_(std::in_place, error.error()) {}

    template <class G>
        requires std::constructible_from<E, G>
    constexpr explicit(!std::is_convertible_v<G, E>) Expected(Unexpected<G>&& error)
        : error_(std::in_place, std::move(error).error()) {}

    [[nodiscard]] constexpr bool has_value() const noexcept { return !error_.has_value(); }
    constexpr explicit operator bool() const noexcept { return has_value(); }

    constexpr void operator*() const noexcept { AIFORMAT_EXPECTS(has_value()); }

    [[nodiscard]] constexpr const E& error() const& noexcept {
        AIFORMAT_EXPECTS(!has_value());
        return *error_;
    }
    [[nodiscard]] constexpr E& error() & noexcept {
        AIFORMAT_EXPECTS(!has_value());
        return *error_;
    }
    [[nodiscard]] constexpr E&& error() && noexcept {
        AIFORMAT_EXPECTS(!has_value());
        return std::move(*error_);
    }

private:
    std::optional<E> error_;
};

} // namespace aiformat::common
