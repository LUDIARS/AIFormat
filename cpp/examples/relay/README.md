# 関数型のリレーの見本

[`RULE_CODE_CPP.md` §C5.10](../../RULE_CODE_CPP.md) の根拠である。同じ処理を、`and_then` などを連ねる書き方と、関数型のリレーの両方で書き、
結果、値が移る回数、スタック、戻り値の渡し方を見比べる。

| ファイル | 中身 |
|---|---|
| [`relay.cpp`](./relay.cpp) | 動かして、2 つの書き方の結果が同じことと、値が移った回数を確かめる |
| [`codegen.cpp`](./codegen.cpp) | 生成コードを見る。リンクも実行もしない |
| [`abi.cpp`](./abi.cpp) | 見えない関数の戻り値が、レジスタに載るかを見る |

## 動かし方

`std::expected` を持つ組 ([§C1.7](../../RULE_CODE_CPP.md)) で行う。

```bash
clang++-19 -std=c++23 -O2 relay.cpp -o relay && ./relay
clang++-19 -std=c++23 -O2 -fstack-usage -c codegen.cpp && cat codegen.su
clang++-19 --target=x86_64-pc-windows-msvc -std=c++23 -O2 -S -emit-llvm -o - abi.cpp | grep '^declare'
```

## 見た結果

2027-01-02、x86-64 の Linux、`-O2`。GCC 13.3 と 14.2、clang 19.1 (libstdc++ 14 と libc++ 19) で見た。**MSVC (cl.exe) では動かしていない。**

`relay.cpp` (4 段。256 バイトの値。4 つの組で同じ)。写した回数は、どれも 0 だった。

| 場合 | 連ねた時に移った回数 | リレーで移った回数 |
|---|---|---|
| 初めから成功する | 3 | 1 |
| 控えを読む | 2 | 2 |
| 途中で失敗する | 1 | 0 |

`codegen.cpp` のスタック (バイト)。

| 処理 | 連ねる (GCC) | リレー (GCC) | 連ねる (clang) | リレー (clang) |
|---|---|---|---|---|
| 小さい値 (`int`) を 3 段で運ぶ | 16 | 16 | 8 | 8 |
| 256 バイトの値を 5 段で運ぶ | 1104 | 576 | 1064 | 552 |
| 借りた 256 バイトの値を見るだけ | 288 | 16 | 280 | 8 |

- **小さい値では、スタックが同じ。** 値はレジスタで渡る。命令の数は、組によってどちらが少ないかが変わる。
- 借りた値を見るだけの処理では、`transform_error` が成功の値も新しい `expected` へ写すので、256 バイトの写しが 1 回増える。

`abi.cpp` (clang 19.1 の `--target`)。見えない関数の戻り値を、レジスタで返すか、呼ぶ側が用意したメモリに書くか。

| 戻り値の型 | x86-64 Linux | AArch64 Linux / Android / Apple | x64 Windows | Arm64 Windows |
|---|---|---|---|---|
| コンストラクタの無い 8 バイト | レジスタ | レジスタ | レジスタ | レジスタ |
| コンストラクタの無い 16 バイト | レジスタ | レジスタ | メモリ | レジスタ |
| 24 バイト | メモリ | メモリ | メモリ | メモリ |
| コンストラクタを持つ 8 バイト (`std::expected` と同じ形) | レジスタ | レジスタ | **メモリ** | **メモリ** |

x64 Windows の決まりは [x64 の呼び出し規約](https://learn.microsoft.com/en-us/cpp/build/x64-calling-convention?view=msvc-170#return-values)の
戻り値の節にある。呼ぶ側から本体が見え、その場に展開されれば、この表は関係しない。
