# AIFormat PR #42 — Astra 6.3 xhigh 技術レビュー

独立レビュー：Astra 6.3 / xhigh（開始時のモデル指定を確認）。公開済みの PR・公開規格資料を対象とし、未公開の製品資料は含めない。

# 総評

**現状のまま規約として確定するのは保留。** 特に、失効した番号の契約、公開後の回収、予算の判定条件を先に直す必要がある。  
3 パターンと既定予算は維持できる。C++ の規定と、プロジェクトが採用する運用規約を区別する。  
対象は [AIFormat PR #42](https://github.com/LUDIARS/AIFormat/pull/42)、head `ab9acd012c5c2a41dc32fc86a9e34762646a2cfa`、base `868fcbcd18db6cece9389c053a720366e575c64a`。C++17・20・23 を対象とした。  
記事原稿および製品実装資料は今回の検証対象外。記事については公開仕様から確認可能な材料と構成案を示す。

# 間違い

## 1. 失効した番号を受け付ける契約と、拒否する契約が混在している

- **場所**　[FORMAT_CONTRACT.md](https://github.com/LUDIARS/AIFormat/blob/ab9acd012c5c2a41dc32fc86a9e34762646a2cfa/FORMAT_CONTRACT.md) §5・§7、[FORMAT_MEMORY_ARCHITECTURE.md](https://github.com/LUDIARS/AIFormat/blob/ab9acd012c5c2a41dc32fc86a9e34762646a2cfa/FORMAT_MEMORY_ARCHITECTURE.md) §9。
- **何が違うか**　`pool` の参照に「番号が生きている」という `pre` を課すと、死んだ番号に「居ない」を返す `post` を試験できない。§7 によれば前提違反時は本体を呼ばないためである。また、`index` だけでは、同じ番号に新しい物が入った後に古い番号を識別できない。世代を確認した直後に別スレッドが破棄できる場合も、確認だけでは安全にならない。
- **根拠**　上記の契約本文。[C++23 N4950 `basic.life`](https://timsong-cpp.github.io/cppwp/n4950/basic.life) の寿命終了後の参照と同一記憶域の再利用。
- **確かさ**　確認済み。
- **直した文章**

> `checked` の参照関数は、失効した番号も受け付ける。生存を `pre` に書かない。番号と世代が一致して生きていれば対象を返し、それ以外は「居ない」を返すことを `post` に書く。生存を呼び出し側が保証する別の関数だけ、これを `pre` にできる。
>
> 番号を使い回すときは、世代の周回時の扱いも決める。`index` のままでは取り違えを防げないので、現状と解消方法を `gaps` に書く。並行して破棄できる領域では、確認から最後の使用まで、ロック、所有権、読み手の登録などで寿命を確保する。

## 2. 「だれも書かない間」と「公開の 1 回だけ」では同期条件が足りない

- **場所**　FORMAT_MEMORY_ARCHITECTURE.md §6、133〜168 行。[cpp/RULE_CODE_CPP.md](https://github.com/LUDIARS/AIFormat/blob/ab9acd012c5c2a41dc32fc86a9e34762646a2cfa/cpp/RULE_CODE_CPP.md) §C6.6・§C6.10。
- **何が違うか**　実時間で書き込みと読み取りが重ならなかったことだけでは、C++ のデータ競合を排除できない。初期化から各読み手までの `happens-before` と、各読み手から破棄・再利用までの順序が要る。公開にはスレッド起動なども使える。`immutable` にも回収が必要な場合がある。既存の §C6.6 は共有メンバに atomic または注釈付き mutex を要求しており、新しい `immutable` と `handoff` の扱いが揃っていない。
- **根拠**　[C++17 N4659 `intro.races`](https://timsong-cpp.github.io/cppwp/n4659/intro.races)、[C++23 N4950 `intro.races`](https://timsong-cpp.github.io/cppwp/n4950/intro.races)、[CWG 1953 の欠陥修正](https://cplusplus.github.io/CWG/issues/1953.html)、[スレッド起動](https://timsong-cpp.github.io/cppwp/n4659/thread.thread.constr)、[`join()`](https://timsong-cpp.github.io/cppwp/n4950/thread.thread.member)。
- **確かさ**　確認済み。
- **直した文章**

> 共有のパターンは、変数のまとまりと、外に見せている期間について決める。変わらない物を非 atomic にするのは、この規約の決定である。
>
> `immutable` は、初期化の完了が各読み手の使用に先行するように公開する。新しいスレッドの起動、ロック、release と acquire による受け渡しなどを使う。公開後に中身を変えない限り、読むたびの同期は要らない。最後の読み取りが終わるまで、破棄と記憶域の再利用を行わない。
>
> `mutable` は、同じ記憶場所への競合する操作の間に `happens-before` を成立させる。読み取りだけの期間には複数の読み手が入れる。書き手への返却方法も決める。
>
> スレッドをまたぐ `immutable` には `publish` を書く。破棄や再利用がありうる領域には `barrier.reclaim` を書く。§C6.6 では、公開後に変えないメンバと、所有権の受け渡しで保護するメンバについても、その条件を `Thread-safety:` に明記できるものとする。

## 3. `release` と `acquire` を指定しただけでは公開にならない

- **場所**　FORMAT_MEMORY_ARCHITECTURE.md §6、150〜157 行。[memory.architecture.json](https://github.com/LUDIARS/AIFormat/blob/ab9acd012c5c2a41dc32fc86a9e34762646a2cfa/examples/memory-architecture/memory.architecture.json) `decal-slots.sharing`。
- **何が違うか**　読み手がどの書き込みの値を観測したかが抜けている。完了フラグを使い回す場合には、前回の完了を読んでしまう場合もある。`relaxed` と `seq_cst` の限界や、C++17 と C++20 の release sequence の違いも説明が必要。
- **根拠**　[`atomics.order` C++17](https://timsong-cpp.github.io/cppwp/n4659/atomics.order)・[C++20](https://timsong-cpp.github.io/cppwp/n4861/atomics.order)・[C++23](https://timsong-cpp.github.io/cppwp/n4950/atomics.order)、[`intro.races` C++17](https://timsong-cpp.github.io/cppwp/n4659/intro.races)・[C++20](https://timsong-cpp.github.io/cppwp/n4861/intro.races)、[操作ごとの順序の制約](https://timsong-cpp.github.io/cppwp/n4950/atomics.types.operations)。
- **確かさ**　確認済み。
- **直した文章**

> `relaxed` は、その atomic への操作の不可分性と、その変数ごとの変更順序を保つ。ほかの変数の公開には使わない。単なる統計の加算などに使う。
>
> 公開には、書き手が中身を書いた後に印を release で書き、読み手が同じ印を acquire で読み、その書き込みか、それに続く release sequence の値を受け取ったことを確かめる。印を繰り返し使うなら、何回目の公開かを区別する。読み終わりを返す条件も別に決める。
>
> C++17 の release sequence には、先頭の release と同じスレッドによる後続の書き込みも条件を満たせば含まれる。C++20 以降は、先頭に続けられるのは atomic な読み取り・変更・書き込みの操作だけである。この違いに依存しない書き方を選ぶ。
>
> `seq_cst` は、これを指定した操作とフェンスの間に共通の全順序を与える。弱い順序の操作をすべてその順に並べるものではない。複数の変数をまとめた更新や、対象の寿命も保証しない。

## 4. `shared_ptr<const T>` の所有と、対象の不変性が混ざっている

- **場所**　FORMAT_MEMORY_ARCHITECTURE.md §6・§8・§9・§10。[スキーマ](https://github.com/LUDIARS/AIFormat/blob/ab9acd012c5c2a41dc32fc86a9e34762646a2cfa/schemas/memory-architecture.schema.json) 783〜808、883〜911 行。
- **何が違うか**　参照数の管理がスレッド安全でも、同じ `shared_ptr` 変数の差し替えや、参照先の書き換えまで安全になるわけではない。`hold: free` は、借用した生ポインタを保持し続けてよいとも読める。さらに `shared` はスキーマで `identity: none` に限られるため、フレームをまたぐ物を一律に番号にする規定と衝突する。
- **根拠**　[C++17 `shared_ptr` のデータ競合規定](https://timsong-cpp.github.io/cppwp/n4659/util.smartptr.shared)、[C++17 の atomic 操作](https://timsong-cpp.github.io/cppwp/n4659/util.smartptr.shared.atomic)、[C++20 の `atomic<shared_ptr<T>>`](https://timsong-cpp.github.io/cppwp/n4861/util.smartptr.atomic.shared)、[C++23 `use_count()` の注意](https://timsong-cpp.github.io/cppwp/n4950/util.smartptr.shared.obs)。
- **確かさ**　確認済み。
- **直した文章**

> `shared_ptr<const T>` では、所有権を表す変数と、指している `T` を分けて考える。`T` を `immutable` とするには、別の経路からも公開後に変更されないことを確かめる。
>
> 同じ所有権を持つ別々の `shared_ptr` は各スレッドで操作できる。同じ `shared_ptr` 変数を読みながら差し替える場合は、ロック、C++17 の `shared_ptr` 用 atomic 操作、または C++20 以降の `std::atomic<std::shared_ptr<const T>>` を使う。`use_count() == 1` を読み手の終了判定にしない。
>
> `shared` の `hold: free` は、自分の所有権を保持する間に限る。`get()` で得たポインタだけにこの許可は引き継がれない。フレームをまたぐ借用には番号を使い、所有権そのものを保持する場合と区別する。

## 5. 非時間的ストアの規則をすべての CPU に適用している

- **場所**　FORMAT_MEMORY_ARCHITECTURE.md §6、170〜171 行。
- **何が違うか**　「キャッシュを通さない書き込みは、release でも並ばない」は対象が広すぎる。x86 の特定のストリーミングストアにはフェンスが必要だが、Arm の `STNP` は非時間的アクセスのヒントを伴う命令であり、同じ規則をそのまま移せない。通常の C++ の書き込みまで独自のフェンスが必要と誤解される。
- **根拠**　[Intel Optimization Reference Manual Vol. 1、§9.4.2〜9.4.5](https://cdrdv2-public.intel.com/814198/248966-Optimization-Reference-Manual-V1-049.pdf#page=355)、[Vulkan の x86 非時間的ストアに関する注記](https://docs.vulkan.org/refpages/latest/refpages/source/vkFlushMappedMemoryRanges.html)、[AArch64 STNP 命令記述](https://www.scs.stanford.edu/~zyedidia/arm64/stnp_gen.html)、[Arm のメモリ順序とバリア](https://developer.arm.com/community/arm-community-blogs/b/architectures-and-processors-blog/posts/memory-access-ordering-part-3---memory-access-ordering-in-the-arm-architecture)。
- **確かさ**　確認済み。
- **直した文章**

> 通常の C++ のメモリアクセスは、C++ のメモリモデルに従って同期する。CPU 固有の命令や、特殊な属性の記憶域を使う場合は、命令、記憶域の属性、読み手、必要な順序を `cache.writes` に書く。
>
> 例えば x86 の `MOVNTDQ` などで別の読み手に渡すデータを書いた場合は、必要なストアを終えてから、完了の印の公開や装置への提出より前に `_mm_sfence()` を置く。これとは別に、読み手との同期を行う。
>
> Arm では、非時間的アクセスのヒント、メモリの属性、共有範囲を区別する。装置との同期には、その API が要求する操作を使い、順序を定めるバリアと完了を待つ操作を区別する。

## 6. ASan では塊の中の再利用を検出できないと断定している

- **場所**　cpp/RULE_CODE_CPP.md §C6.10、787〜788 行。FORMAT_MEMORY_ARCHITECTURE.md §2 `faults`。
- **何が違うか**　通常の ASan が知らないのは、独自アロケータ内部の論理的な解放である。ライブラリの注釈や手動の poison があれば検出可能な期間がある。再割り当てして同じアドレスが再びアクセス可能になると、古い参照と新しい参照の区別はできない。単なる塗りつぶしと ASan の poison も別の処理である。
- **根拠**　[Clang AddressSanitizer のコンテナ対応](https://clang.llvm.org/docs/AddressSanitizer.html)、[ASan の手動 poison](https://github.com/google/sanitizers/wiki/AddressSanitizerManualPoisoning)、[Microsoft の独自アロケータ対応](https://learn.microsoft.com/en-us/cpp/sanitizers/asan-runtime?view=msvc-170)。
- **確かさ**　確認済み。規約に書かれた GCC 13 の実験自体は未確認。
- **直した文章**

> 独自のアロケータが大きな確保を保持したまま、その一部を論理的に解放しても、通常の ASan はその出来事を自動では認識しない。解放した範囲を ASan に知らせれば、再び使用を許すまでのアクセスを検出できる場合がある。対応するコンテナにも同様の注釈がある。
>
> 同じ場所を再び使用できる状態に戻した後は、アドレスだけで古い参照と新しい参照を区別できない。番号の世代や借用期間の検査を併用する。`poison` はデータの塗りつぶし、`asan` は ASan へのアクセス可否の通知を表す。

## 7. 記入例のスレッド数、キャッシュ行、SIMD 幅が揃っていない

- **場所**　FORMAT_MEMORY_ARCHITECTURE.md §4・§5。memory.architecture.json 29〜36、128〜148 行。
- **何が違うか**　`actors.sharing` はゲームスレッドだけが触る宣言だが、`false_sharing` では複数スレッドに分担させている。16 体単位でも、配列の先頭がキャッシュ行境界に揃わなければ行を共有しうる。また、偽共有は一方が書き、もう一方が別の値を読む場合にも起きる。SIMD の幅には要素型が必要。
- **根拠**　[Linux の偽共有の説明](https://docs.kernel.org/kernel-hacking/false-sharing.html)、[Arm の Neon と SVE の区別](https://learn.arm.com/insights/sve/)、[Clang の AVX 組み込み関数の仕様](https://clang.llvm.org/doxygen/avxintrin_8h.html)。
- **確かさ**　確認済み。
- **直した文章**

> `false_sharing` には、同じキャッシュ行にある別の値を複数のコアが使い、少なくとも一方が書く場合の対策を書く。分担の境目を揃える場合は、行の大きさの想定、各配列の先頭の並び、要素の大きさも書く。
>
> `simd` には、要素型、対象命令、同時に扱う要素数、必要な並び、端数の処理、使えない環境での処理を書く。例えば 32 ビット浮動小数点数なら、256 ビットの AVX で 8 要素、128 ビットの Neon で 4 要素を扱う。SVE では実行時のベクトル長と有効な要素を使う。

`actors` の現状を単一スレッドとするなら、記入例の `false_sharing` は「ゲームスレッドだけが書くため、処理の分担による行の取り合いはない」に直す。

## 8. 署名の検証で、実行中のメモリ改変まで防げると読める

- **場所**　FORMAT_MEMORY_ARCHITECTURE.md §7。memory.architecture.json `tuning-tables.secrecy`。
- **何が違うか**　署名によって確認できるのは、信頼した公開鍵に対する検証時点のデータである。検証後の平文や実行中の処理の完全性までは保証しない。また、鍵と処理が同じプロセスにあることだけで、すべての相手に対する保護を「時間稼ぎ」とするのも広すぎる。`guard-page` の説明も継続的な読み取り専用保護と混ざっている。
- **根拠**　[libsodium の署名検証](https://doc.libsodium.org/public-key_cryptography/public-key_signatures)、[libsodium の秘密データの管理](https://doc.libsodium.org/memory_management)、[Windows のガードページの動作](https://learn.microsoft.com/en-us/windows/win32/memory/creating-guard-pages)、[C23 N3096 §7.26.6.2](https://www.open-std.org/jtc1/sc22/wg14/www/docs/n3096.pdf)、[C++23 `<cstring>`](https://timsong-cpp.github.io/cppwp/n4950/cstring.syn)。
- **確かさ**　確認済み。
- **直した文章**

> `against` には、相手が読めるもの、書き換えられるもの、信頼する場所を書く。配布物、保存中のデータ、読み込み時のデータ、実行中の平文について、守れる範囲を分ける。
>
> 署名の検証は、信頼した公開鍵で検証した時点のデータを確かめる。検証した後のメモリの書き換えを継続して防ぐものではない。秘密を保持する場合は、平文の複製、ログ、ダンプ、退避先、消去方法を決める。
>
> 通常の `memset` による消去は、最適化で取り除かれる場合がある。C++17〜23 では対象環境が保証する消去関数を使う。C23 の `memset_explicit` を C++23 の標準機能として扱わない。アクセス禁止、読み取り専用、初回アクセスを通知するガードページも区別する。

## 9. 契約の記入例が、自身の「緩い契約」の注意に反している

- **場所**　FORMAT_CONTRACT.md §3・§4・§5。[damage_cnt.hpp](https://github.com/LUDIARS/AIFormat/blob/ab9acd012c5c2a41dc32fc86a9e34762646a2cfa/examples/memory-architecture/damage_cnt.hpp) 21〜32 行。
- **何が違うか**　本文の `apply_damage` は常に 0 を返す実装でも通る。`parse_damage` は範囲外の入力に対して 0〜999 のどの値でも通り、§4 の「拒否」が結果に現れない。`read_level` も、保存値が有効な場合に常に 1 を返す実装を排除できない。`clamp` の説明も範囲外の値をどちらの端に寄せるかが抜けている。
- **根拠**　上記の本文と例の条件式を照合。[C++17 `clamp`](https://timsong-cpp.github.io/cppwp/n4659/alg.clamp)、[C++23 `clamp`](https://timsong-cpp.github.io/cppwp/n4950/alg.clamp)。
- **確かさ**　確認済み。入力範囲外の製品仕様は未確認。
- **直した文章**

> 条件には、戻り値の範囲に加えて、入力と結果の関係を書く。`apply_damage` は、受けた量が残り以上なら 0、それ以外なら引いた残りを返す。`clamp` は `lo <= hi` を前提とし、`x < lo` なら `lo`、`hi < x` なら `hi`、それ以外なら `x` を返す。
>
> 外部入力の関数は、拒否、既定値への置き換え、範囲内への補正のどれを行うか先に決める。拒否する仕様なら、成功と失敗を区別できる戻り値を使い、失敗の場合も `post` に書く。`nullable` は null のときと、有効な値があるときの両方を約束する。

# 不足

## 10. 予算に収まったと判定するための計上範囲が足りない

- **場所**　FORMAT_MEMORY_ARCHITECTURE.md §1・§3・§13。memory.architecture.json `budget`。
- **何が不足か**　合計の上限は環境をまたいで判断しやすく、CPU と GPU の間で取り分を調整できる。一方、合計だけでは専用 VRAM の枯渇を見落とす。統合メモリでは同じ確保の二重計上が起きる。転送中の複製、入れ替え時の新旧データ、確保済みの空き、管理領域などの扱いも決まっていない。複数のライブラリが個別に製品全体の予算を使い切る余地もある。
- **根拠**　[Vulkan の統合 GPU と専用 GPU の説明](https://docs.vulkan.org/guide/latest/memory_allocation.html)、[ヒープとメモリ種別](https://docs.vulkan.org/refpages/latest/refpages/source/VkPhysicalDeviceMemoryProperties.html)、[実行中に変化するヒープ予算](https://docs.vulkan.org/refpages/latest/refpages/source/VkPhysicalDeviceMemoryBudgetPropertiesEXT.html)、[資源が要求する確保サイズと並び](https://docs.vulkan.org/refpages/latest/refpages/source/VkMemoryRequirements.html)。
- **確かさ**　確認済み。
- **足す文章**

> 既定の `total` は製品全体の上限である。製品は各サービスとライブラリに取り分を割り当てる。共有する確保は、計上する持ち主を 1 つに決める。
>
> 統合メモリでは同じ確保を CPU と GPU の両方から使っても 1 回だけ数える。転送元と転送先が別の確保なら、それぞれ数える。専用 VRAM がある環境では、`total` に加えて主記憶と GPU の各ヒープに上限を設け、どの上限も超えないようにする。`shared` はアクセスできる側を表すため、実際に消費するヒープも `placement.memory` に書く。
>
> 取り分には、多重化したフレーム、新旧のデータが同時にある期間、展開・転送用の一時領域、解放待ち、管理情報、並びのための空き、断片化による余裕を含める。コンテナのメンバを個別に宣言しない場合も、そこで確保する容量は持ち主の予算に含める。
>
> 使用中の量、確保している量、同じ時点での全体の最大値を区別する。領域ごとの最大値の合計を、実測した全体の最大値として扱わない。上限に近づいたときの動作と、確保が実際に失敗したときの動作を決める。安全に解放できない物は、予算を理由に先に解放しない。

記入例の取り分を加算すると以下になる。

| 環境 | CPU | GPU | 合計 | 宣言された `total` |
|---|---:|---:|---:|---|
| mobile | 7 MiB | 32 MiB | 39 MiB | なし |
| desktop | 25 MiB | 128 MiB | 153 MiB | なし |

これは記入例にある 4 領域の取り分の合計であり、実測値ではない。特に mobile は §3 で推奨している統合メモリの例として、`total` を記入するとよい。製品独自の上限を使うなら、既定値から変更した理由も示す。

## 11. 予算の環境名が欠けても「未決定」として検出されない

- **場所**　schemas/memory-architecture.schema.json 33〜100、333〜345、1169〜1245 行。FORMAT_MEMORY_ARCHITECTURE.md §3。
- **何が不足か**　`bytes` の値が `null` なら `gaps` を要求するが、キーが無い場合は同じ扱いにならない。環境名の誤記、同名の環境・領域、`grow` と未定の上限も残る。非対象の環境に 0 を明示する表現もない。
- **根拠**　[当該スキーマ](https://github.com/LUDIARS/AIFormat/blob/ab9acd012c5c2a41dc32fc86a9e34762646a2cfa/schemas/memory-architecture.schema.json)、[JSON Schema Draft 2020-12 の検証規定](https://json-schema.org/draft/2020-12/json-schema-validation)、[`additionalProperties` の規定](https://json-schema.org/draft/2020-12/json-schema-core)。
- **確かさ**　確認済み。下表はスキーマの使用キーワードをメモリ上で簡易評価した結果。指定の `check-jsonschema` は未実行。

| 記入例への変更 | 簡易評価 |
|---|---|
| 変更なし | 通る |
| 1 領域から `bytes.desktop` を削除 | 通る |
| 1 領域の環境名を `moblie` だけにする | 通る |
| 2 つの環境を同名にする | 通る |
| 同じ領域をもう一度追加する | 通る |
| `grow`、取り分 `null`、全体の `gaps` あり | 通る |
| 取り分 `null`、全体の `gaps` なし | 拒否 |
| `identity: index`、領域の `gaps` なし | 拒否 |

- **足す文章**

> 環境名と領域名は、それぞれ重複させない。各領域の `bytes` には、全体で宣言した環境を過不足なく書く。使わない環境は 0、上限が未決定の環境は `null` とする。欠落と未決定を 0 として集計しない。
>
> `grow` は、取り分の上限まで拡張する動作とする。上限に到達した後の動作も書く。環境名の照合、名前の重複、取り分の合計、未計上の確認が終わるまでは「予算内」と判定しない。

0 を採用する場合は `bytes` の `minimum` を 0 に変更する。`grow` と `null` の組み合わせの制限はスキーマでも追加できる。環境名の突き合わせと合計は別の検査に分ける。

## 12. GPU の同期で、読み戻しと再利用の条件が抜けている

- **場所**　FORMAT_MEMORY_ARCHITECTURE.md §6 `barrier.gpu`・`reclaim`。memory.architecture.json `decal-slots.barrier`。
- **何が不足か**　CPU から GPU への一方向の説明だけになっている。CPU のスレッド間同期、ホストキャッシュの管理、GPU のメモリ依存関係、GPU 完了待ちは別々に必要性を判断する。単に「フレームの後」と書いても、最後の使用が完了したか判断できない。
- **根拠**　[Vulkan の同期例](https://docs.vulkan.org/guide/latest/synchronization_examples.html)、[`vkFlushMappedMemoryRanges`](https://docs.vulkan.org/refpages/latest/refpages/source/vkFlushMappedMemoryRanges.html)、[`vkInvalidateMappedMemoryRanges`](https://docs.vulkan.org/refpages/latest/refpages/source/vkInvalidateMappedMemoryRanges.html)、[マップ範囲の制約](https://docs.vulkan.org/refpages/latest/refpages/source/VkMappedMemoryRange.html)、[`vkFreeMemory` の完了条件](https://docs.vulkan.org/refpages/latest/refpages/source/vkFreeMemory.html)。
- **確かさ**　確認済み。
- **足す文章**

> `barrier.gpu` には、書き手と読み手、転送の向き、対象範囲、キュー、使用する API の同期方法を書く。
>
> Vulkan で CPU から GPU へ渡す場合は、CPU の書き込みを完了させ、非コヒーレントなマップ領域は必要な範囲を flush してから提出する。転送先には転送の書き込みから実際の読み手への依存関係を設定する。必要に応じて画像のレイアウト遷移とキュー間の所有権移動を行う。
>
> GPU から CPU へ読み戻す場合は、GPU の書き込みをホストから読めるようにし、完了を待ってから、非コヒーレントな範囲を invalidate する。対象範囲は `nonCoherentAtomSize` と確保の終端の制約を守る。コヒーレントな記憶域でも、使用の完了待ちは省かない。
>
> `reclaim` には、その資源を最後に使ったすべての提出について、完了を確かめるフェンスやタイムラインの値を書く。転送元の再利用と、転送先の破棄の条件は分ける。

## 13. 3 パターンを複合して使う場合の記入例が足りない

- **場所**　FORMAT_MEMORY_ARCHITECTURE.md §6。schemas/memory-architecture.schema.json `sharing`・`barrier`。
- **何が不足か**　読み書きロックは既存の `lock` で書ける。二重バッファも既存の分類で書けるが、公開だけを記入すると、読み手が使用中の面を上書きできてしまう。`atomic_ref` は型だけを見て分類すると誤る。
- **根拠**　[C++17 の共有 mutex](https://timsong-cpp.github.io/cppwp/n4659/thread.sharedmutex.requirements)、[C++23 の共有 mutex](https://timsong-cpp.github.io/cppwp/n4950/thread.sharedmutex.requirements)、[`atomic_ref` C++20](https://timsong-cpp.github.io/cppwp/n4861/atomics.ref.generic)・[C++23](https://timsong-cpp.github.io/cppwp/n4950/atomics.ref.generic)。
- **確かさ**　確認済み。
- **足す文章**

> `kind` は、宣言された型の名前だけで決めず、対象の期間にどのようにアクセスするかで決める。異なる役割の変数を別の件にする。

| 対象 | `kind` | 書く内容 |
|---|---|---|
| 二重バッファの各面 | `mutable` | `by: handoff`。書き込み、公開、読み取り、返却の順 |
| 公開する面と世代の印 | `atomic` | どの公開を読み取ったか。返却の印の順序も指定 |
| 読み書きロックで保護した値 | `mutable` | `by: lock`。読み手は共有ロック、書き手は排他ロック |
| `atomic_ref<T>` を適用する値 | `atomic` | 適用期間、必要な並び、操作の順序 |
| 公開後に変更しない共有対象 | `immutable` | 公開方法と、所有権による寿命の確保 |
| GPU と共有する領域 | CPU 側のアクセスに応じて選ぶ | GPU 側の同期は `barrier.gpu`、返却は `reclaim` |

> 二重バッファでは、公開する面を切り替えただけで古い面を再利用しない。その面のすべての読み手が返却したことを確かめる。返却が間に合わないときは、待つ、更新を見送るなどの動作を決める。
>
> C++20 以降の `std::atomic_ref<T>` には、trivially copyable な対象を使い、`required_alignment` を満たす。対象の寿命はすべての `atomic_ref` より長くする。対象を参照する `atomic_ref` が存在する間は、その対象へのアクセスを `atomic_ref` 経由に限る。対象全体とその部分を別々の `atomic_ref` で同時に扱わない。

## 14. 形だけ埋まりやすい項目と、条件を付けるべき項目がある

- **場所**　FORMAT_MEMORY_ARCHITECTURE.md §2・§4・§5。schemas/memory-architecture.schema.json 174〜194、317〜323、491〜495、646〜693 行。cpp/RULE_CODE_CPP.md §C6.11。
- **何が不足か**　領域ごとに無条件で必須の項目が 19 個ある。`null` や「使わない」の反復が増える一方、`copy: bits` の条件、`const` と所有権移動の関係が曖昧。`secrecy.means` は空配列も許す。
- **根拠**　[スキーマ本文](https://github.com/LUDIARS/AIFormat/blob/ab9acd012c5c2a41dc32fc86a9e34762646a2cfa/schemas/memory-architecture.schema.json)、[C++17 のバイト複製条件](https://timsong-cpp.github.io/cppwp/n4659/basic.types)、[C++23 のバイト複製条件](https://timsong-cpp.github.io/cppwp/n4950/basic.types)、[`std::move` の規定](https://timsong-cpp.github.io/cppwp/n4950/forward)、[C++17 のコピー省略](https://timsong-cpp.github.io/cppwp/n4659/class.copy.elision)、[C++23 のコピー省略](https://timsong-cpp.github.io/cppwp/n4950/class.copy.elision)、[clang-tidy の解析範囲](https://clang.llvm.org/extra/clang-tidy/checks/bugprone/use-after-move.html)。
- **確かさ**　項目数と規格上の制約は確認済み。記入負担の程度は推測。
- **足す文章**

> 宣言の必須項目は、運用の判断に使うものとする。省略時の意味が一意に決まる項目は、次のとおりに扱う。

| 項目 | 提案 |
|---|---|
| `budget.setting` | 任意。省略時は外部設定なし |
| `faults` | 任意。省略時は `[]` |
| `moves` | 任意。省略時は移動なし。移動する場合は必須 |
| `cache.false_sharing` | 複数スレッドから同じ行に触れ、少なくとも一方が書く場合に必須 |
| `layout.simd` | SIMD を選ぶ場合に必須。省略時は使用しない |
| `secrecy.key` | 鍵を使う手段で必須 |
| `secrecy.means` | 保護対象がある場合は空配列を禁止。未対策なら `gaps` に明記 |
| `gaps`・`budget.usage`・`secrecy` | 必須を維持。未調査と対象なしを区別する |

> `copy: bits` は、同じ型の適切に生存している別の対象へ、オブジェクト表現を複製してよい場合に使う。型が trivially copyable であること、重なりうる部分オブジェクトでないこと、所有権や外部登録を複製しても問題がないことを確認する。アロケータが扱う型を限定できない場合は、格納されたすべての物に `bits` を許可しない。
>
> 所有権を受け渡す予定のある変数は、必要なムーブができるように宣言する。`std::move` は値を移したことを保証する操作ではない。名前を持つ変数を消費する関数に渡すときに使い、同じ型のローカル変数を値で返すときは原則として `return value;` と書く。移動後の値を再代入まで使わないことは、この規約の制限である。`bugprone-use-after-move` が検出できる範囲には限りがある。

## 15. 記事では、予算と寿命の関係を具体例で先に示す

- **場所**　記事の構成案。原稿未取得のため、現行の節への指摘ではない。
- **何が不足か**　PR の設計本文の順に全項目を紹介すると、読者は書式を覚えることに意識を取られやすい。予算内に収めるという主張から、なぜ公開と回収の設計が要るのかまで、ひとつの例でつなぐ必要がある。
- **根拠**　[PR の設計本文](https://github.com/LUDIARS/AIFormat/blob/ab9acd012c5c2a41dc32fc86a9e34762646a2cfa/FORMAT_MEMORY_ARCHITECTURE.md)、[Vulkan のメモリ確保の説明](https://docs.vulkan.org/guide/latest/memory_allocation.html)、[Vulkan の資源解放条件](https://docs.vulkan.org/refpages/latest/refpages/source/vkFreeMemory.html)、[Clang AddressSanitizer](https://clang.llvm.org/docs/AddressSanitizer.html)。
- **確かさ**　構成上の懸念は推測。以下は新規の説明案。
- **足す文章**

> 例えば、使っている資源が 300 MiB、次に読み込む資源が 180 MiB、展開に使う一時領域が 64 MiB あるとする。切り替えの途中で三つが同時に必要なら、使用量は 544 MiB になる。読み込みが終わった後の量だけを調べても、512 MiB の予算を守れるかは分からない。
>
> 古い資源をいつ手放せるかは、最後に使う処理がいつ終わるかで決まる。描画の提出が終わっても、GPU が読み終わっていないことがある。そこで、確保する量、持ち主、公開の時点、返却の条件を先に決める。型と契約と検査は、その決まりに合わせて選ぶ。

この数字は説明用の仮定であり、製品の実測値ではない。

**構成案**

1. 切り替え中の 544 MiB が予算を超える例。
2. 統合メモリと専用 VRAM で計上方法が変わる理由。
3. 領域の取り分、配置、満杯時の動作。
4. 3 パターンと、公開・使用・返却の順。
5. 型、契約、ASan、世代番号がそれぞれ確認できること。
6. 現在の書式検査と、今後必要な実行時の検査。

**図 1　切り替え中のピーク**

横軸を時間、縦軸を MiB とした積み上げ図。旧資源 300 MiB、新資源 180 MiB、展開用 64 MiB を別色にし、512 MiB に水平線を引く。三つが重なる期間の 32 MiB 超過と、旧資源を安全に解放できる時点を示す。

**図 2　二重バッファの公開と返却**

書き手、読み手、GPU の 3 本の時間軸を置く。面 A の書き込みと公開、読み手が取得する時点、GPU への提出と完了、面 A を返す時点を矢印で結ぶ。その間に書き手が面 B を作る。公開の印と、再利用できることを示す印を別の色にする。

公開記事には、個別製品の不具合、内部ファイル名、内部の計測記録を載せない。既定予算は設計上の選択と明記し、一般的な端末の実測値として紹介しない。

## 記事化に関する後続の方針

記事ではメモリ予算（容量・配置・ピーク・計測）と、メモリ安全・アクセス（寿命・所有権・同期・秘匿）を分ける。上記の例は独立レビュー時の説明案であり、規約の採用判定とは区別する。

# 決定への異議

なし。

変わらない変数を非 atomic に限定すること、3 パターン、既定予算、領域ごとの配置選択、サービスごとの追跡実装は維持できる。C++ 自体は変更しない `std::atomic<T>` の使用も許すので、非 atomic の選択はプロジェクトの規約だと明記する。

# 確かめられなかったこと

- 別途の原稿・製品実装資料は取得できなかったため、製品の現行実装・個別修正・計測結果は判定していない。
- PR 本文にある 146 件の試験、19 種の拒否、clang・GCC での契約例の実行、GCC 13 の ASan 実験は再実行していない。
- スキーマは取得した JSON と記入例を使ってメモリ上で条件を簡易評価した。正式な JSON Schema 検査器による独立検証と C++ のビルドは行っていない。
- C++ の根拠は公開された N4659・N4861・N4950 の規格草案と欠陥修正を使用した。ISO の販売版との逐語照合はしていない。
- 実行モデルが指定の Astra6.3 であることは、このレビュー環境から独立に確認できなかった。
- 独立レビュー実行時点ではコード変更、PR への書き込み、コメント、マージ、配備は行っていない。本レビュー提出 PR は報告文書のみを追加する。

# 次にやるべき 1 つと、その理由

**`checked` の参照契約を先に直し、生成 → 破棄 → 同じ番号の再利用 → 古い番号での参照、という 1 本の試験を規約の記入例にする。**

現行の `pre` では、確認したい失効時の動作を試験する前に止まる。この例を通して、失効した番号を正常な入力として受け付ける条件、世代の照合、参照中の寿命の確保、返却後の再利用までを一貫して説明できる。

# 追記：レビューの固定対象と最新差分の受入条件

本レビューは上記の `ab9acd012c5c2a41dc32fc86a9e34762646a2cfa` のみを対象とする。提出時の #42 head は `e16485e0169a6d6c1afc7f3b5513d2141eb96e2d` で、[差分](https://github.com/LUDIARS/AIFormat/compare/ab9acd012c5c2a41dc32fc86a9e34762646a2cfa...e16485e0169a6d6c1afc7f3b5513d2141eb96e2d) は再審査していない。最新の RAM 比率に関する規定を受け入れるときの追加試験案は以下。合格済み試験ではない。

| 宣言 `total` | `ram_fraction` | 検出 RAM（合成値） | 期待する実効上限 |
|---:|---:|---:|---:|
| 536870912 B | 0.25 | 1 GiB | 268435456 B（256 MiB） |
| 536870912 B | 0.25 | 2 GiB | 536870912 B（512 MiB） |
| 536870912 B | 0.25 | 4 GiB | 536870912 B（512 MiB） |

1 GiB のケースで計上ピークが上限と等しい場合と 1 バイト超える場合を区別する。`total: null` はスキーマ上許されても予算遵守は確定できない。比率指定時に `total` キー欠落は不正形状。合成値の算術検証、実行時の強制、実測ピークは別々に検証する。正式採用の保留を解除するものではない。
