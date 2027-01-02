// Domain: gameplay
#pragma once
// FORMAT_CONTRACT.md の記入例。
//   int apply_damage(int hp, int damage);
//   int parse_damage(int raw);            // raw はネットワークから来る
//   int read_level(const int* saved);     // セーブが無ければ null
#include <lorica/contract_overlay.hpp>

#include <utility>

namespace example::contract {

// values: hp=derived, damage=derived
inline constexpr auto apply_damage = [](auto on) {
    return std::move(on)
        .pre([](int hp, int) { return 0 <= hp && hp <= 100; }, "hp は 0..100")
        .pre([](int, int damage) { return 0 <= damage && damage <= 999; }, "damage は 0..999")
        .post([](int r, int hp, int damage) { return r == (damage < hp ? hp - damage : 0); }, "引いた残り。0 を下回らない");
};

// values: raw=input
inline constexpr auto parse_damage = [](auto on) {
    return std::move(on)
        .post([](int r, int) { return 0 <= r && r <= 999; }, "どんな入力でも 0..999")
        .post([](int r, int raw) { return raw < 0 || raw > 999 || r == raw; }, "範囲の中なら、そのまま");
};

// values: saved=nullable
inline constexpr auto read_level = [](auto on) {
    return std::move(on)
        .post([](int r, const int* saved) { return saved != nullptr || r == 1; }, "セーブが無ければ 1")
        .post([](int r, const int*) { return 1 <= r && r <= 99; }, "1..99");
};

} // namespace example::contract
