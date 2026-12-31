// CASE=0 は正しい使い方。1 以上は、組み立てに失敗しなければならない。
#include "loose.hpp"

#include <cstdint>
#include <limits>

#ifndef CASE
#define CASE 0
#endif

struct grass_sway {
    static constexpr char why[] = "草の揺れ。見た目だけで、当たり判定にも保存にも使わない";
    static constexpr float lo = -1.0f;
    static constexpr float hi = 1.0f;
};
struct smoke_alpha {
    static constexpr char why[] = "煙の濃さ";
    static constexpr float lo = 0.0f;
    static constexpr float hi = 1.0f;
};
using Sway = precision::loose<float, grass_sway>;
using Alpha = precision::loose<float, smoke_alpha>;

static_assert(sizeof(Sway) == sizeof(float));
static_assert(std::is_trivially_copyable_v<Sway>);
static_assert(Sway(0.5f).settle() == 0.5f);
static_assert((Sway(0.9f) + Sway(0.9f)).settle() == 1.0f);
static_assert(Sway(std::numeric_limits<float>::quiet_NaN()).settle() == -1.0f);
static_assert(Sway(-std::numeric_limits<float>::infinity()).settle() == -1.0f);

float vertex_offset(float phase) { return (Sway(phase) * 0.5f).settle(); }

#if CASE == 1  // 普通の値へ黙って戻す
float f(Sway s) { return s; }
#elif CASE == 2  // 判定に使う
int f(Sway s) { if (s) return 1; return 0; }
#elif CASE == 3  // 比べて分岐する
int f(Sway a, Sway b) { return a < b ? 1 : 0; }
#elif CASE == 4  // 添字に使う
int f(const int* p, Sway s) { return p[s]; }
#elif CASE == 5  // 別の理由の値と混ぜる
auto f(Sway s, Alpha a) { return s + a; }
#elif CASE == 6  // 番号を粗くする
precision::loose<std::uint32_t, smoke_alpha> f(1u);
#elif CASE == 7  // 普通の値を黙って粗くする
Sway f() { return 1.0f; }
#elif CASE == 8  // 理由を書かない
struct no_why { static constexpr char why[] = ""; static constexpr float lo = 0, hi = 1; };
precision::loose<float, no_why> f(1.0f);
#elif CASE == 9  // 普通の計算へ混ぜる
float f(float hp, Sway s) { return hp - s; }
#endif
