# 契約の書式

C++ の関数の契約を、**1 か所に 1 回だけ**書き、試験・観測・動作前の検証で共用するための書式。

- 契約の道具は Lorica の `Lorica::contracts`。何を契約にするかの規約は
  [RULE_CODE_CPP.md §C5.9](./cpp/RULE_CODE_CPP.md) が正本で、本書は**ファイルの形**を定める。
- メモリの運用は [FORMAT_MEMORY_ARCHITECTURE.md](./FORMAT_MEMORY_ARCHITECTURE.md) に書く。
- 記入例は [`examples/memory-architecture/damage_cnt.hpp`](./examples/memory-architecture/damage_cnt.hpp)。
- 2026-12-31 の指示で新設した。TypeScript の契約は対象外で、今の形を続ける。

## 1. 使い道と、今できること

| 使い道 | 分かること | 状態 (2026-12-31) |
|---|---|---|
| 試験 | 選んだ入力で成り立つか | **使える** (Lorica の `test()`) |
| 観測 | 実際の呼び出しで守られたか | Augur の対応待ち。それまでは §6 |
| 動作前の検証 | 全部の入力で成り立つか | Augur で設計中 |

## 2. ファイル

- `contracts/<対象>_cnt.hpp` に置く。`<対象>` は、型かモジュールの snake_case。
- 先頭に `// Domain: <名前>` を書く (§C8.7)。
- 名前空間は `<サービス>::contract`。
- 契約 1 つにつき変数 1 つ。変数の名前は、関数と同じにする。メンバ関数は `<型>_<関数>` を snake_case で書く。
- 製品のソースから include しない。include するのは、試験と Augur だけ。

## 3. 形

契約は「重ねる先を受け取り、条件を付けて返す関数」として書く。重ねる先は、試験なら本物の関数、観測なら差し込んだ本体になる。

```cpp
inline constexpr auto apply_damage = [](auto on) {
    return std::move(on)
        .pre([](int hp, int) { return 0 <= hp && hp <= 100; }, "hp は 0..100")
        .post([](int r, int hp, int) { return 0 <= r && r <= hp; }, "hp は増えず、0 を下回らない");
};
```

- 条件は、**式 1 つを返すラムダ**にする。文を並べない。長ければ `.pre` を分ける。
- 引数の型は、関数と同じにする。暗黙の変換に頼らない。使わない引数は、名前を書かない。
- `post` は、最初の引数が戻り値、残りが関数の引数。メンバ関数は、対象の物が関数の引数の先頭に来る。
- 条件に副作用を書かない。例外を投げない。
- 文は「守るべきこと」を書く。違反の記録と試験の失敗に、そのまま出る。
- 引数を書き換える関数では、`post` に書き換えられる引数を使わない。書き換えた後の値が見えるため。

本体の途中の条件とループの不変条件は、契約ファイルではなく本体に `LORICA_CONTRACT_ASSERT` で書く。
不変条件は、ループの本体の先頭に置く。

## 4. 値の出どころ

引数が、どこから来る値かを書く。`pre` に書いてよいかが、これで決まる。

| 出どころ | 意味 | 書き方 |
|---|---|---|
| `input` | 外から来る。どんな値もありうる | **`pre` に書かない**。境界で調べて拒否し、`post` で結果を約束する |
| `nullable` | null がありうる | `pre` で null を禁じない。null のときの結果を `post` に書く |
| `derived` | 呼び出し側のコードから範囲が分かる | `pre` に書く。呼び出し側が守る |

契約の直前に、1 行のコメントで書く。書いていない引数は `derived` とみなす。

```cpp
// values: hp=derived, raw=input
```

Augur が出どころを読めるようになったら、機械で読む形をここに定める。

## 5. 何から書くか

| 場所 | 書く条件 |
|---|---|
| 外部の値を受ける関数 | 受け付けた値の範囲 (`post`) |
| `batch` の確保 | 大きさと並びの前提。戻り値は null か、並びを守った場所 |
| `pool` の生成 | 満杯のときの戻り値。それ以外は、返した番号が生きている |
| `pool` の破棄・参照 | 番号が生きている (`pre`)。`checked` の領域では、死んだ番号に「居ない」を返す (`post`) |
| `explicit` の破棄 | 作った物で、まだ消していない |
| 計算 | あふれ、0 除算、範囲 |

**緩い契約に注意する。** 誤った実装でも通るなら、条件が足りない。`clamp` の「結果は lo 以上 hi 以下」だけでは、
いつも `lo` を返す実装も通る。「範囲の中なら x のまま」も書く。

## 6. Augur への登録

`augur.contracts.json` の形は変えない。Augur が本書の形を読めるようになるまで、次のとおりにする。

- 新しい契約は `_cnt.hpp` に書き、gtest で `test()` を使う。`augur.contracts.json` には登録しない。
- 観測が要る受け入れ条件だけは、今の形 (`<name>.contract.hpp` の `augur::predicates`) で登録する。
- **同じ条件を両方に書かない。**
- 既存の `.contract.hpp` は、対応が入ってから移す。

## 7. 試験での使い方

```cpp
TEST(ApplyDamage, Contract) {
    constexpr auto checked = game::contract::apply_damage(LORICA_CONTRACT(game::apply_damage));
    EXPECT_TRUE(checked.test(100, 30));   // 前提も結果も守られた
    EXPECT_EQ(checked.test(-1, 30).status, lorica::contracts::test_status::precondition_failed);
}
```

契約と関数は同じ名前なので、`using namespace <サービス>::contract` を書かず、名前空間を付けて呼ぶ。
境界値、前提を破る値、領域の端 (満杯、空、消した後) を入れる。
`test()` は、前提が破れていれば関数を呼ばない。

## 8. 確かめること

- [ ] 条件が 1 か所だけにある。本体で同じ検査を繰り返していない
- [ ] `input` の値を `pre` に書いていない
- [ ] 誤った実装でも通る、緩い契約になっていない
- [ ] 前提を破る試験がある
