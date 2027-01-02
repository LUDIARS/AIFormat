# C++ コード規約 (C++ Code Conventions)

LUDIARS の C++ リポジトリで **C++ のコードとビルド定義を書くときの規約**。

C++ は、コンパイルが通っても未定義動作・ODR 違反・プラットフォーム差が残る言語である。
本書は、それを記憶ではなく **型・ビルド設定・ゲート** で縛ることを目的とする。
柱は 3 本の既決事項 (Concept で契約を型にする / Revisor Praesidium の脆弱性検査を書く側へ
前倒しする / テストで境界と決定性を固定する) と、それを機械担保するための 6 本 (ビルド基盤、
失敗の型、所有権と寿命、リアルタイムと決定性、API の形、運用) からなる。

- **適用対象**: LUDIARS の C++ リポ (Ergo / Pictor / Ludellus-Native / AdventureCube /
  KuzuSurvivors 等) の C/C++ ソースとヘッダ、`CMakeLists.txt` / `*.cmake` /
  `CMakePresets.json`、シェーダ (`shaders/*`)。`third_party/` 配下は §C4.8 の同梱条件だけを適用する。
- **関連規約**: 全言語共通 [`RULE_CODE.md`](../RULE_CODE.md) / テスト [`RULE_TEST.md`](../RULE_TEST.md) /
  技術スタック [`RULE_TECH_STACK.md`](../RULE_TECH_STACK.md) / 入口 [`HARNESS.md`](../HARNESS.md) /
  レビュー [`common/REVIEW_CODE_QUALITY.md`](../common/REVIEW_CODE_QUALITY.md)・
  [`common/REVIEW_VULNERABILITY.md`](../common/REVIEW_VULNERABILITY.md)・
  [`local-app/REVIEW_VULNERABILITY_LOCAL.md`](../local-app/REVIEW_VULNERABILITY_LOCAL.md)・
  [`common/REVIEW_DESIGN.md`](../common/REVIEW_DESIGN.md)・[`common/REVIEW_QUALITY.md`](../common/REVIEW_QUALITY.md) /
  ツール設定 [`cpp/README.md`](./README.md)。
- **RULE_CODE.md 第 II 部の全規約は C++ にも適用する。本書は C++ 固有の追加・具体化だけを書く。**
  同じ内容を二重に定義しない。C++ について本書と RULE_CODE が食い違う箇所は本書を優先する
  (例: MSVC の `/utf-8` は RULE_CODE §17 から本書 §C4.2 を参照する)。

この文書が C++ 規約の **正本**。ツール設定の正本は [`cpp/`](./)、スキルと harness は
ここを直接参照する (末尾「運用」)。

## 読み方

- **ID**: `§C<柱>.<番号>` は安定参照 ID。番号は変えず、欠番を再利用しない。廃止した規約は
  「§Cn.m 欠番 (廃止理由)」の行で残す。新しい規約は各柱の末尾に新番号で足す。
- **必須 / 推奨**: 規約はすべて必須で、見出しに「— 必須」と書く。規約の中の推奨事項は「(推奨)」で始まる独立した箇条に書き、
  ゲートで落とさずレビューで指摘する。
- **各規約の欄**: 規約文 → **根拠** (実リポの証拠パス) → **担保** `[memory|hook|gate — 手段]` →
  **関係** (具体化元の RULE_CODE §N / RULE_TEST §N。無いものは「新規」)。
- **「新規・変更する」**: merge-base からの変更範囲 (変更行・変更 TU・変更ヘッダを include する TU) を
  指す (§C9.6)。既存コードへの遡及は「既存コードへの適用方針」に従う。
- **用語**:
  - **規則表** = [`cpp/rules/cpp-rules.mjs`](./rules/cpp-rules.mjs)。hook と `cpp-build-policy` gate が同じ表を使う (§C9.5)。
    担保欄に書いた正規表現は要約であり、検出範囲は規則表を正とする。
  - **自リポの target** = そのリポの prefix (`ergo_` 等) を持つ CMake target。
  - **外部由来** = 信頼境界の外から来た値: ネットワーク、ファイル (セーブ・設定・アセット)、HTTP、IPC、
    環境変数、実行時ロードしたライブラリの戻り値。
  - **ロジック層** = リプレイやサーバ照合の対象として、リポが設計宣言 (RULE_CODE I-3) に列挙し、規則表の設定 `cpp-rules.json` の
    `logicDirs` (ディレクトリ。§C7.2〜§C7.4 の規則表) と baseline の `ludiars_cxx_mark_logic_layer(<target>)` (target。§C7.4 の configure 検査) の
    両方に同じ範囲を宣言したもの。片方だけでは、もう片方の検査が効かない (書き方は `cpp/README.md`)。
  - **境界層** = 外部由来のバイト列をデコード・エンコードする target (シリアライズ層・ネットワーク層)。リポが設計宣言に列挙し、
    baseline の `ludiars_cxx_enable_strict_warnings(<target>)` を付けて宣言する (§C2.6 / §C2.7)。
  - **GPU target** = Vulkan をリンクするか、`<PREFIX>_WITH_VULKAN` などの GPU option で有効になる target。
  - **baseline** = [`cpp/LudiarsCxxBaseline.cmake`](./LudiarsCxxBaseline.cmake) が定義する
    INTERFACE target `ludiars_cxx_usage` と `ludiars_cxx_warnings`。

## 柱の一覧

| 柱 | 内容 | 由来 |
|----|------|------|
| **C1** | Concept と型による契約 (値の契約は §C5.9 の Lorica の契約) | ユーザ既決 |
| **C2** | Revisor Praesidium の脆弱性対応を書く側へ取り込む | ユーザ既決 |
| **C3** | テスト | ユーザ既決 |
| **C4** | ビルド基盤・ツールチェイン (C1〜C3 を機械担保する前提。C++23 が下限、想定コンパイラは clang と MSVC) | 追加 (標準は 2026-12-21、想定コンパイラは 2026-12-24 にユーザ既決) |
| **C5** | 失敗の型と例外の境界、契約 | 追加 (契約は 2026-12-21、実装を Lorica にすることは 2026-12-24 にユーザ既決) |
| **C6** | 所有権・寿命・並行・永続化、ナル安全 | 追加 (ナル安全は 2026-12-24 にユーザ既決) |
| **C7** | リアルタイム処理と決定性 (ゲーム固有) | 追加 |
| **C8** | API の形・命名・依存の衛生、ドメインとモジュールの単位 | 追加 (§C8.7〜§C8.9 は 2026-12-24 にユーザ既決) |
| **C9** | 機械担保と運用 | 追加 |

---

## C1. Concept と型による契約

- **§C1.1 制約のないテンプレート引数の禁止 — 必須**: 新規・変更する関数テンプレートのうち、次の 3 種類は制約を必須とする。
  値として保持・ムーブ・破棄するだけの型引数は対象外。
  - (1) 引数を呼び出すもの → `std::invocable` などで制約する。
  - (2) `Args&&...` を転送して T を構築するもの → `std::constructible_from<T, Args...>` で制約する。
  - (3) 演算子やメンバを使うもの → 名前付き concept で制約する。
  - 根拠: `Ergo/include/ergo/physics2d/world.h:58` の for_each_body は契約がコメントにしかない。`math/pool.h:101,139` の create は無制約。手本は `math/mat.h:28` の `Scalar T`。
  - 担保: [hook + gate — 規則表が、追加行で制約の無い呼び出し型の引数 (`Fn` / `F` / `Func` / `Function` / `Callback` / `Visitor` / `Pred` / `Handler` / `Callable` など) と `Args&&...` を検出する。concept 定義とテンプレートテンプレート引数は除外。正確なパターンは規則表を正とする]
  - 関係: RULE_CODE §8 の C++ 具体化
- **§C1.2 SFINAE の禁止 — 必須**: 新規・変更する宣言では、オーバーロード選択に `std::enable_if`、`void_t` による検出、
  戻り値型 `decltype` による SFINAE を使わない。requires 節、標準 concept、`if constexpr (Concept<T>)` を使う。
  SFINAE が目的でない decltype / declval は対象外。
  - 根拠: `Ergo/include/ergo/blackboard/property.h:23-28` の自作 `has_eq` は `std::equality_comparable` で置き換えられる。
  - 担保: [hook + gate — 規則表の `enable_if|void_t`。gate — clang-tidy `modernize-use-constraints`。Praesidium の tripwire にはスタイル規則を混ぜない]
  - 関係: 新規
- **§C1.3 条件付きメンバは宣言側で制約する — 必須**: テンプレート引数によって使えるかが変わるメンバは、宣言側の requires 節
  (`requires (N >= 3)`) で制約する。本体の `if constexpr` で return を省くこと、本体の `static_assert` で可否を判定することは禁止。
  非型テンプレート引数の値域も requires 節に書く。
  - 根拠: `Ergo/include/ergo/math/vec.h:34-44` では `Vec<2,float>::z()` がコンパイルを通り、return のない UB になる。`mat.h:44` の identity() は requires 式で可否を判定できない。
  - 担保: [gate — 自リポの target で `-Wreturn-type` (MSVC C4715)。エラー化 (`-Werror=return-type` / `/we4715`) は §C4.3 の `LUDIARS_CXX_WARNINGS_AS_ERRORS` に従う。§C3.5 の否定 static_assert]
  - 関係: 新規
- **§C1.4 concept の置き場所と命名 — 必須**: 標準の `<concepts>` / `<iterator>` / `<ranges>` で表せる制約は自作しない。
  ドメイン concept の定義 (`concept X =`) は各モジュールの公開ヘッダ直下の `concepts.h` にだけ書く。
  複数モジュールで共有する concept は下層の共通モジュール (Ergo なら ergo_common) に置く。
  - 根拠: Ergo の CLAUDE.md は `ergo_<domain>` 同士の cross-import を禁止している。Ludellus-Native は C++20 なのに concept が 0 件。
  - 担保: [hook + gate — 規則表が `concepts.h` 以外に追加された `concept\s+\w+\s*=` を検出。Anatomia の membership とレイヤ検証]
  - 関係: RULE_CODE §3・§4 の具体化
- **§C1.5 静的多態と動的多態の使い分け — 必須**: **concept を既定とし、virtual の `I<Name>` (または C ABI) は次の境界に限る。**
  concept テンプレートを次の境界の型として公開しない。
  - **継承ではなく concept を使う** (2026-12-24 指示)。ただし、concept にすると設計が乱れる場合と、性能が下がる場合はその限りではなく、
    下の境界に当たらない場所でも継承 (virtual) を選んでよい。そのときは、どちらの理由で継承にしたか (性能なら計測した値) を型の宣言のコメントに書く (RULE_CODE §17)。
  - (1) 実行時にロードする共有ライブラリとの境界 (§C1.8) / (2) DLL・so の export /
    (3) 型の集合が開いている (他モジュールやホストが後から型を足す) 異種コンテナ。型の集合が閉じている (同じヘッダで列挙できる) 場合は
    `std::variant` を使う (§C2.5) / (4) 起動時に選ぶバックエンド。
  - 同じ契約を `I<Name>` と concept の両方で独立に定義しない。
  - `I<Name>` は public virtual デストラクタを持ち、非 static データメンバを持たず、コピーを禁止する。
  - `ERGO_HOT` (§C7.1) を付けた関数の中のループ本体では、virtual 呼び出しと、std::function・関数ポインタ経由の間接呼び出しを禁止する
    (ループの外で 1 回だけ解決して、テンプレート引数か concept で受ける)。
  - 判定表 (上の行から順に、最初に当てはまる行を選ぶ):

    | 条件 | 選ぶもの |
    |------|---------|
    | (1) 実行時ロードする共有ライブラリとの境界 / (2) DLL・so の export | `I<Name>` または C ABI (`extern "C"` の関数表) |
    | (4) 起動時に選ぶバックエンド | `I<Name>` |
    | (3) 型の集合が開いている異種コンテナ | `I<Name>` |
    | 型の集合が閉じている異種コンテナ | `std::variant` (§C2.5) |
    | それ以外 (同じビルドの中のジェネリックな処理) | concept で制約したテンプレート |

  - 根拠: virtual を既定にすると柱 C1 と衝突し、concept をそのまま境界に出すと ABI が壊れるので、判定できる境界条件で線を引く。
    `ERGO_PLUGIN_DIR` は tools/ergo (TypeScript) のローダで C++ の境界ではない (`Ergo/spec/setup/config-reference.md:11`)。
  - 担保: [hook + gate — 規則表が `class I[A-Z]\w*` 本体の非 static データメンバを検出。gate — clang-tidy `cppcoreguidelines-virtual-class-destructor`・`cppcoreguidelines-special-member-functions`、`-Wnon-virtual-dtor` (エラー化は §C4.3)。memory — 上の判定表を cpp-conventions と REVIEW_DESIGN の C++ 項目で確かめる。ERGO_HOT 内のループの間接呼び出しはレビュー]
  - 関係: Ergo CLAUDE.md の SOLID-D / I の具体化
- **§C1.6 読み取り専用の引数はビュー型で受ける — 必須**: 新規・変更する API では、所有しない読み取り専用の引数を
  `std::string_view` / `std::span<const T>` / `std::span<const std::byte>` で受ける。`(const T* data, size_t size)` の 2 引数と
  `const std::vector<T>&` は使わない。null 終端を要求する C API に直接渡す引数だけ `const std::string&` / `const char*` を許す。
  ビュー型の寿命は §C6.5。
  - 根拠: `Ergo/include/ergo/gpu_particle/gpu_backend.h:77`、`Ludellus-Native/native/src/world/proto/datagram.h:37`、`line_framer.cpp:5` などネットワークの入口に (ptr,size) が 26 箇所。Ludellus-Native の span は 0 件。
  - 担保: [hook + gate — 規則表が公開ヘッダ追加行の `\(\s*const\s+[\w:]+\s*\*\s*\w+\s*,\s*(std::)?size_t` と `const\s+std::vector<` 引数を検出。`modernize-avoid-c-arrays` と `pro-bounds-*` は担保にしない]
  - 関係: REVIEW_VULNERABILITY (境界外アクセス) の具体化
- **§C1.7 言語・ライブラリ機能の採否表 — 必須**: 次の表で「不採用」の機能は新規に導入しない。標準は C++23 でコンパイルする (§C4.1) が、
  C++23 で入った個々の機能は、4 つの toolchain (MSVC / Apple clang / Android NDK / Praesidium 用 clang) で使えることを確認し、この表に追記してから使う
  (4 つのうち一部でだけ使えない機能は、使ってよいリポの条件を表に書く)。
  表に無い C++23 機能は「未確認 = 使わない」として扱う。C++26 以降の機能は不採用 (標準の上限は C++23。§C4.1)。
  C++26 の契約 (`pre` / `post` / `contract_assert`) だけは、同じ形を §C5.9 の Lorica の契約で先に書く。
  - 標準ライブラリ機能の有無は `__cplusplus` ではなく feature-test マクロ (`__cpp_lib_expected` など) で判定する
    (GCC 13 の `-std=c++23` では `__cplusplus` が 202100L で、版の比較を誤る)。
  - (推奨) ranges の views のパイプラインを `ERGO_HOT` の関数や毎フレームのループに入れない。
  - **coroutine を使う条件** (2026-12-25 決定。Boost.Asio の非同期 I/O に限る):
    - (1) 型は `boost::asio::awaitable`、開始は `boost::asio::co_spawn` だけを使う。`promise_type` を自作せず、`co_yield` / `std::generator` は使わない。
      使ってよいのはネットワークとタイマーの待ちで、計算やゲームの進行の分割には使わない。`ERGO_HOT` の関数では使わない (フレームがヒープに置かれる。§C7.1)。
    - (2) **例外**: `co_spawn` に渡す最上位の coroutine は §C5.3 の境界として扱う。中で全部の例外を catch してログに残すか、完了ハンドラで
      `std::exception_ptr` を受けて処理する。`asio::detached` は例外を黙って捨てる (受付のループが止まっても誰も気づかない) ので、
      中で全部 catch している coroutine にだけ使う。
    - (3) **寿命**: `co_spawn` で切り離す coroutine の引数は、値か `std::shared_ptr` で受け取る。参照・`std::string_view`・`std::span` の引数は、
      呼び出し側がその場で `co_await` して終わりまで待つ coroutine に限る。切り離した coroutine が `this` を使うクラスは、`io_context` を止めて
      スレッドを join してから破棄するか、`shared_from_this` で自分を生かす。キャプチャを持つラムダの coroutine は、ラムダのオブジェクトが
      coroutine の終わりまで生きている場所 (同じ関数の中で `co_await` する場合) に限る。
    - (4) **ロック**: `std::mutex` などのロックを持ったまま `co_await` しない (再開するスレッドが変わりうるうえ、待つ間ほかを止める)。共有する状態は strand で守る。
  - 根拠: Praesidium (RV-PRAESIDIUM-03) は TU ごとに `clang --analyze` を実行するので BMI 前提の import を解析できない。MSVC・Xcode・NDK の間で BMI に互換性がない。
  - 担保: [hook + gate — CMake `CMAKE_CXX_SCAN_FOR_MODULES OFF`、規則表の `^\s*(export\s+)?module\b|^\s*import\s+[<\w"]` と、
    自作の coroutine (`co_yield`・`promise_type`・`std::coroutine_handle`・`<generator>` など)。memory — coroutine の条件 (2)〜(4) (REVIEW_CODE_QUALITY)]
  - 関係: RULE_CODE §18 を言語機能へ拡張

  | 機能 | 採否 | 条件・理由 |
  |------|------|-----------|
  | concepts / requires / `std::span` / `std::bit_cast` / `<bit>` / `std::endian` / `std::numbers` / `std::cmp_*` / 指示付き初期化子 / `char8_t` | 採用 | C++20 の前提機能 (§C1〜§C8 が依存) |
  | ranges のアルゴリズム | 採用 | views のパイプラインは上の (推奨) を参照 |
  | modules (`module` / `import`) | 不採用 | Praesidium の TU 単位解析と toolchain 間の BMI 非互換 |
  | coroutine (`co_await` / `co_return`) | 条件付き | Boost.Asio の非同期 I/O に限る。例外と寿命の扱いは上の「coroutine を使う条件」。GCC 13、clang 18・19、clang 18 + libc++ 18 で動くことを確かめ、clang 18 の `--analyze` も通る (2026-12-25)。MSVC は VS 2019 16.8 から対応 |
  | coroutine の自作の型・`co_yield`・`std::generator` | 不採用 | フレームの寿命と例外の扱いをリポごとに作ることになる |
  | 浮動小数の `std::from_chars` | 不採用 | Xcode 16 / NDK r27 の libc++ に無い。§C2.2 の共通ヘルパを使う |
  | 浮動小数の `std::format` | 不採用 | Apple の deployment target で使えない。整数・文字列の `std::format` は採用 (推奨止まり、§C2.1) |
  | `std::expected` (C++23) | 条件付き | 直接使ってよいのは、**そのリポをビルド・検査する組の全部で `__cpp_lib_expected` が定義されるリポだけ**。1 つでも無ければ §C5.1 の自前の `Expected` を使う。組ごとの結果は下の表 |
  | その他の C++23 機能 | 未確認 | 4 toolchain で確認後、この表へ行を足す PR を先に出す |
  | 契約 (`pre` / `post` / `contract_assert`、C++26 の P2900) | 不採用 (Lorica で代替) | clang と MSVC のどちらでもコンパイルできない (2026-12 時点で実装があるのは GCC 16 の実験的な実装だけ)。§C5.9 の Lorica の契約で書き、想定コンパイラ (§C4.11) の両方が `__cpp_contracts` を持った時点で置き換える |
  | `[[assume]]` (C++23) | 不採用 | 条件が偽なら UB になり、契約 (§C5.9) と逆向きに働く。最適化のヒントが要る箇所は計測してから個別に Issue で決める |
  | C++26 以降の機能 | 不採用 | §C4.1 の上限 (C++23) |

  `std::expected` を確かめた結果 (2026-12-25。`-std=c++23`、`and_then` まで):

  | 組 | `__cpp_lib_expected` | 確かめ方 |
  |----|----------------------|---------|
  | clang 18 + libstdc++ 13 (Praesidium の検査ホスト。Ubuntu 24.04 の既定) | **無い** | 実行した。libstdc++ が `__cpp_concepts >= 202002L` を求め、clang 18 は 201907L |
  | clang 19 + libstdc++ 13 | 202211 | 実行した |
  | GCC 13 | 202211 | 実行した |
  | clang 18 + libc++ 18 (Android NDK r27 の libc++ と同じ世代) | 202211 | 実行した。NDK そのものでは未確認 |
  | MSVC (VS 2022 / 2025 の runner) | 使える | `std::expected` を使う Genius の CI がビルドしている |
  | Apple clang | Xcode 15 以降 (`and_then` などは 15.3 以降) | Apple の対応表。実機では未確認 |

  そのため、Praesidium で検査するリポ (`praesidium.json` を持つリポ) は、検査ホストの clang が 19 以上になるまで `std::expected` を使えない。
  すでに `std::expected` を使っているリポ (Concordia・Genius・Lictor) は、Linux の clang の CI を 19 以上にし、`praesidium.json` を置く前に検査ホストを上げる。
- **§C1.8 実行時ロードと外部 C ABI のミラー — 必須**:
  - (1) 実行時にロードするライブラリは絶対パスに解決し、解決できなければエラーにする (相対パスへの縮退は禁止)。
    Windows は `LoadLibraryExW(path, nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32)` を使い、
    `LoadLibrary(A|W)` は禁止。POSIX は `RTLD_NOW | RTLD_LOCAL` を使う。
  - (2) 外部 C ABI の手書きミラーはライブラリごとに 1 つの `<lib>_abi.h` に置き、対象とする上流の版を書き、
    全 struct に `sizeof` と `offsetof` の static_assert を付ける。TU 内へのコピーは禁止。
  - (3) ロード時に版シンボルか版 API を検査し、不一致なら拒否する。シンボルはロード時に 1 つの関数表へ全部解決する。
  - (4) ロードしたライブラリからのコールバックは §C5.3 の noexcept 境界とする。
  - 根拠: `Ludellus-Native/native/src/input/mediapipe_hand_source.cpp:42-114` と `mediapipe_pose_source.cpp:40-` が `MpBaseOptions` 等のミラーを重複して持ち、static_assert は 0 件。hand_source.cpp:264 は `if (resolve_error) resolved = library_file;` で相対パスへ黙って縮退し、:267 は検索フラグなしの `LoadLibraryW` で DLL planting の余地がある。
  - 担保: [hook + gate — 規則表が `\bLoadLibrary(A|W)?\s*\(` を禁止し、`dlopen\(` / `LoadLibraryExW\(` を `*_loader.cpp` の外で検出。`<lib>_abi.h` の static_assert のコンパイル。`LoadLibrary` は Praesidium に足さず、規則表 (変更範囲) に残す (「Revisor への提案」2)]
  - 関係: RULE_CODE §13 の隣接領域。local-app/REVIEW_VULNERABILITY_LOCAL (DLL サイドローディング) を書く側から具体化

## C2. Revisor の脆弱性対応を取り込む

- **§C2.1 禁止 API を Praesidium より広く定める — 必須**: 新規・変更するコードでは、Praesidium の字句規則が拒否する呼び出し
  (Revisor `spec/feature/praesidium.md` RV-PRAESIDIUM-01 の `native.unbounded-copy`・`native.unbounded-scan`・`native.stack-allocation`・
  `native.command-execution`・`native.insecure-temp-name`・`native.symbol-alias` など。対象の関数と書き方は RV-PRAESIDIUM-01 を正とし、本書に写さない) に加えて、
  `strncpy`、`strtok`、`scanf/sscanf/fscanf` (幅を指定した書式を含む)、`atoi/atol/atof`、`std::sto*`、`rand/srand` を使わない。
  - 書式文字列がリテラルでない printf 系と std::format 系も禁止する。
  - `snprintf` は、上限が `sizeof(配列)`・書式がリテラル・戻り値を `n < 0 || n >= sizeof(buf)` で検査、の 3 条件を満たす形だけ許す。
  - 例外はリポに 1 つのロガー実装ファイル (§C8.4) の `vsnprintf` 転送に限る。転送する関数に `[[gnu::format(printf, N, 0)]]`
    (N は書式引数の位置。メンバ関数では暗黙の this が 1 番目。可変長引数の入口は `(printf, N, N + 1)`) を付け、clang / GCC の
    `-Wformat-nonliteral` を抑制せずに通す。MSVC の C4774 にはこの属性が効かないので、`#if defined(_MSC_VER)` の中に限り §C9.4 の形式で
    `#pragma warning(disable: 4774)` を push / pop する (`#if` の外に書くと clang / GCC の `-Wunknown-pragmas` になり、Praesidium の警告パスで落ちる)。
    MSVC は `gnu::` の属性を解釈しないので、属性は clang / GCC のときだけ展開するマクロで付けてよい (Ergo では共通マクロ表の `ERGO_LOG_*` の名前にする)。
  - 加えて、clang-tidy `bugprone-unsafe-functions` が LLVM 19 で報告する既定一覧と More 一覧 (`asctime`・`setbuf`・`rewind`・`vfork`・`bcopy` など) も禁止とする。
  - (推奨) 文字列の組み立ては `std::format` を使う (必須にはしない。浮動小数は §C1.7 の表に従う)。
  - 根拠: `Ergo/src/ui_layout/binding.cpp:62` (sscanf)。`src/custos/http_server.cpp:100` は外部の Content-Length を stoul で読み、`-1` が巨大値に折り返す。`Ludellus-Native/native/src/render/avatar_sdf_report.cpp:10-13` は非リテラル書式を snprintf に渡す。
  - 担保: [hook + gate — 規則表 (§C2.1 で追加した関数の主担保。Praesidium が関数ごと拒否するもの (`native.unbounded-copy` の関数と `alloca` 系) は規則表に持たず Praesidium に任せる)、
    Praesidium の字句規則 (hook では Revisor `src/praesidium/rules.mjs` の `sourceFindings`、gate では Revisor の preflight)。解析対象のユニットでは、
    Praesidium が force-include する `baseline.h` (RV-PRAESIDIUM-06) がマクロ・別名・関数ポインタ経由の `strcpy` なども警告パスで拒否する。
    gate — `-Wformat=2` (MSVC `/w44774`。`-Werror=format-nonliteral` / `-Werror=format-security` / `/we4774` へのエラー化は §C4.3)、clang-tidy `bugprone-unsafe-functions` (LLVM 19 の既定一覧と More 一覧だけ。関数名を足す CustomFunctions は LLVM 20 以降)・`cert-err34-c` (atoi 系)・`cert-msc50-cpp` (rand)・`cert-err33-c`。
    §C2.1 で追加した関数は Praesidium に足さず規則表に残す (「Revisor への提案」1)]
  - 関係: 新規 (RULE_CODE §13 は外部プロセス起動の規定でありそちらに委ねる)
- **§C2.2 文字列から数値への変換 — 必須**: 整数は `std::from_chars` で変換し、`ec` と全文字を消費したことを検査する。
  浮動小数は共通ヘルパ 1 箇所 (例: `ergo::parse_double`。ロケール非依存、Expected を返す) を経由する。
  `std::sto*` を catch と組み合わせて成否を判定する書き方、失敗時に既定値へ化けさせる書き方は禁止。
  - 根拠: `Ergo/src/shuriken_migrator/migrator.cpp:56-153` (105 行目は空の `catch(...)`)、`src/ui_layout/binding.cpp:16`。浮動小数の from_chars は Xcode 16 と NDK r27 の libc++ に無い。
  - 担保: [hook + gate — 規則表の `std::sto(i|l|ll|ul|ull|f|d|ld)\(`。gate — clang-tidy `cert-err34-c` (LLVM 20 で `bugprone-unchecked-string-to-number-conversion` に改名される。固定版の 19 にはこの名前しか無い)]
  - 関係: RULE_CODE §9 の具体化
- **§C2.3 信頼境界のバイト列は境界付きリーダで読む — 必須**: 外部由来のバイト列は、読むたびに残量を検査する `ByteReader` を通して読む。
  - ヘッダ長・本体長・要素数・チャンク長には名前付き定数の上限を置き、超えたら確保・seek・recv の **前に** 拒否する。
  - 外部由来の長さを、検査なしで `reserve` / `resize` / `seekg` / `recv` に渡さない。
  - **テンプレートは薄い型の層に限る**。残量と長さの検査は非テンプレートの .cpp 関数 (例: `take_bytes(size_t) -> Expected<std::span<const std::byte>>`) に実装し、
    ヘッダの `take<T>()` はそれを呼んで §C2.5 の復元をするだけにする (Praesidium は変更ヘッダを main file として解析するが、
    関数テンプレートの本体は、解析するユニットがインスタンス化した箇所でしか解析しないため。RV-PRAESIDIUM-03)。
  - 根拠: `Ergo/src/custos/http_server.cpp:116-120` は本体を上限なしで recv する。`src/sound/audio_decoder.cpp:97-104` は検査なしで seekg する。`Ludellus-Native/native/src/world/proto/bytes.h:48-49` の `take<T>()` は検査がヘッダ内にあり、分担の是正対象。
  - 担保: [gate — cpp-tidy で `clang-analyzer-optin.taint.TaintedAlloc` を有効化する (LLVM 19 で名前付きで使える taint 系はこれだけ。既定の taint source は scanf 系で、fread / recv で読んだ長さは検出しない)。recv / read / fread を source にする GenericTaint の Config は LLVM 20 以降で入れる (「未実装の担保」)。それまでは §C3.8 のコーパス再生 CTest と Praesidium native 解析が主担保。Praesidium は `optin.taint` を checker 集合に入れない (「Revisor への提案」4)]
  - 関係: RULE_CODE §9・§12、RV-PRAESIDIUM-02 のネイティブ版
- **§C2.4 バイナリレイアウトを固定する — 必須**: GPU バッファ・wire・ファイル形式とバイト列を共有する struct には、
  `static_assert(sizeof)`、全フィールドの `offsetof`、`std::endian` の明示を必須とする。外部由来の入力を struct へ直接
  `read` / `memcpy` / `reinterpret_cast` することは禁止し、フィールドごとにバイト順を明示して読む。GPU 側の正本は §C2.12。
  - 根拠: `Ergo/src/gpu_particle/particle_system.cpp:24` の `EmitterUBO` に static_assert が無い。`src/sound/audio_decoder.cpp:38-58,82-99` は pack した struct へ直接 read する。
  - 担保: [hook + gate — 規則表が `vkCmdPushConstants` / `memcpy(mapped` に渡す型と同じファイルに static_assert が無い場合を検出。§C2.12 の reflection CTest]
  - 関係: RULE_CODE §12 の具体化
- **§C2.5 型パンと reinterpret_cast は許可リスト制 — 必須**: `reinterpret_cast` は次の 2 つに限り、
  `// NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): <理由> (§C2.5)` を付ける。
  (a) OS / C API の境界 (sockaddr、dlsym、void**)、(b) `char*` / `std::byte*` / `unsigned char*` との相互変換。
  - 自前の union による型パンは禁止し、新しい直和型は `std::variant` で書く (Vulkan 等の C 定義 union と既存の tagged union は対象外)。
  - バイト列からの値の復元は 1 箇所にまとめ、trivially-copyable concept と `std::bit_cast` で行う。長さ検査は §C2.3 の .cpp 側。
  - SPIR-V は `std::vector<uint32_t>` で読み、サイズが 4 の倍数であることを検査する。
  - 根拠: 同じ SPIR-V ローダが 3 箇所にコピーされている (`Ergo/src/particle/renderer.cpp:195-200`、`src/render/stage_renderer.cpp:228-234`、`Ludellus-Native/native/src/render/color_primitive_batch.cpp:34`)。
  - 担保: [hook + gate — 規則表 (注釈の無い `reinterpret_cast`)。gate — clang-tidy `cppcoreguidelines-pro-type-reinterpret-cast`・`bugprone-casting-through-void`、UBSan alignment。`pro-type-union-access` は使わない]
  - 関係: 新規
- **§C2.6 キャストと縮小変換 — 必須**: C スタイルキャストと関数形式キャストは禁止。`.size()` に由来する値、プロトコルの長さ・要素数・
  オフセットを **狭い型** (変換先のビット幅が小さい、または符号が変わる型) へ入れるときは `narrow<T>()` (値が変わったら失敗を返す) を使う。
  素の `static_cast` は、直前の比較で上限を保証している場合に限る。境界層の target には `-Wconversion -Wsign-conversion` を必ず付ける (baseline の `ludiars_cxx_enable_strict_warnings`)。
  - 根拠: `Ludellus-Native/native/src/world/proto/datagram.cpp:32` は `static_cast<uint16_t>(rows.size())` で黙って切り詰める。`.size()` から狭い型への変換は 40 件。
  - 担保: [hook + gate — 規則表 (C スタイル・関数形式のキャスト、`static_cast<(int|u?int(8|16|32)_t)>\([^)]*\.size\(\)\)`)。gate — clang-tidy `cppcoreguidelines-pro-type-cstyle-cast`・`google-readability-casting`、境界層の strict warnings。境界層の target と fuzz_corpus の CTest には、baseline の `ludiars_cxx_enable_sanitizers(<target> IMPLICIT_CONVERSION)` で clang の `-fsanitize=implicit-integer-truncation,implicit-integer-sign-change` を付ける (clang 以外では未実施を検証結果に書く)]
  - 関係: RULE_CODE §8 の具体化
- **§C2.7 整数オーバーフロー — 必須**: 外部由来の値を含むオフセット・長さ・要素数の計算は、オーバーフローしない比較の形
  (`len > size - offset`、`count > max / stride`) で事前に検査する。sizeof を引く減算は、被減数が sizeof 以上であることを先に確かめる。
  符号付きと符号なしの比較には `std::cmp_*` を使う。
  - 意図した wraparound (ハッシュ、チェックサム、§C7.2 の RNG) は `ergo::wrapping_mul` などの専用関数に閉じ、その関数を §C3.7 の suppression ファイルに
    理由付きで登録する (`-fsanitize=unsigned-integer-overflow` は定義された wraparound も報告するため)。
  - 根拠: `Ergo/src/sound/audio_decoder.cpp:97-104`。正しい例は `Ludellus-Native/native/src/render/swapchain_capture.cpp:207`。
  - 担保: [gate — `-Wsign-compare`、§C3.7 の UBSan、境界層に `ludiars_cxx_enable_sanitizers(<target> UNSIGNED_INTEGER_OVERFLOW)` (clang の `-fsanitize=unsigned-integer-overflow`)]
  - 関係: REVIEW_VULNERABILITY の整数オーバーフロー項目を書く側から定めたもの
- **§C2.8 未初期化を作らない — 必須**: 新規・変更するローカル変数とメンバは宣言時に初期化する。Vulkan や OS の C 構造体は `{}` で値初期化してから
  フィールドを設定する。性能のために未初期化を意図するバッファは、理由コメント付きの専用型でだけ許す。
  - 根拠: pNext の未初期化はドライバ内部の UB になり追跡できない。既存コードは概ね `{}` で書かれている (`Ergo/src/particle/renderer.cpp:197`)。
  - 担保: [gate — clang-tidy `cppcoreguidelines-init-variables`・`cppcoreguidelines-pro-type-member-init` (警告扱い)、clang/gcc の debug・sanitizer preset で `-ftrivial-auto-var-init=pattern`]
  - 関係: 新規
- **§C2.9 標準ライブラリの hardening — 必須**: debug・テスト・sanitizer の preset では、baseline の `LUDIARS_CXX_HARDENING=ON` で
  `_GLIBCXX_ASSERTIONS` と `_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_EXTENSIVE` を付ける。MSVC は既定の `_ITERATOR_DEBUG_LEVEL` を上書きせず (LNK2038 回避)、ABI を変えない `_MSVC_STL_HARDENING=1` を付ける。
  hardening はビルドの全 target に同じ値で付け、target ごとに付け外ししない (§C4.10。付け方は `cpp/README.md`)。
  `std::out_of_range` を catch して分岐する書き方はしない。
  - 配布するビルド (release の preset) のコンパイラ・リンカのハードニングは baseline に持たせず、Lorica (`LUDIARS/Lorica`) の
    `lorica_harden_target(<target> EXTENDED)` で付ける。同じフラグを baseline や target ごとの `target_compile_options` に書かない。
    - Lorica の基本 profile (`EXTENDED` を付けない `lorica_harden_target(<target>)`):
      - Windows (MSVC 互換) は `/GS /sdl /guard:cf` とリンクの `/guard:cf /DYNAMICBASE /NXCOMPAT` (64 bit は `/HIGHENTROPYVA`)。
      - Linux (GCC / Clang) は `-fstack-protector-strong`・PIC (実行ファイルは `-pie`)・リンクの RELRO / NOW / noexecstack に加え、
        標準ライブラリの hardening マクロ (libstdc++ の `_GLIBCXX_ASSERTIONS`、libc++ の FAST。古い libc++ はモードを無視しうる)、
        最適化構成 (Release / RelWithDebInfo / MinSizeRel) の `_FORTIFY_SOURCE` (GCC / Clang 12+ は 3、それより前は 2)、
        `-fstack-clash-protection` と `-fcf-protection=full` (x86-64) か `-mbranch-protection=standard` (AArch64) を求める。
        FORTIFY と stack clash・CET / BTI は configure で確かめて付ける best effort で、使えなければ警告を出し、FORTIFY は実効 2 に下げるか外し、フラグは外す (configure は止めない)。
    - `EXTENDED` が求めるもの (1 つでも欠ければ configure が失敗する。黙って弱めない):
      - Linux は GCC 12+ / Clang 18+ の x86-64 / AArch64 (64 bit ABI) で、libstdc++ の assertions か libc++ の EXTENSIVE、
        最適化構成すべてで実効の `_FORTIFY_SOURCE=3`、`-fstack-clash-protection` と CET / BTI の両方、`-ftrivial-auto-var-init=zero`。
      - MSVC は 19.44+ (x64) で、`_MSVC_STL_HARDENING` と `_MSVC_STL_DESTRUCTOR_TOMBSTONES` を解する STL と `/CETCOMPAT` を受け付けるリンカ
        (両マクロを 1 にし、リンクに `/CETCOMPAT` を付ける)。clang-cl は基本 profile だけを使える。
    - それ以外の toolchain (Apple clang、Android NDK など) では基本 profile も `EXTENDED` も configure が失敗する。`EXTENDED` を付ける preset は
      `lorica_extended_hardening_supported(<var>)` で確かめる。詳細と限界は Lorica の `spec/feature/security-contracts.md` (SPEC-LR-EXTENDED)。
    - Lorica の profile は標準ライブラリの hardening マクロを target ごとに付け、それまでの定義を置き換える (Linux は基本 profile も `EXTENDED` も
      `-U` と `-D` の組で、MSVC は `EXTENDED` が `_MSVC_STL_*` を定義する)。このため Lorica の profile は、同じ実行ファイル・共有ライブラリにリンクする、
      ソースからビルドする全 target に同じ profile で付け (§C4.10)、基本 profile も `EXTENDED` も `LUDIARS_CXX_HARDENING` と同じ preset では使わない
      (baseline がビルド全体に付けた値が Lorica を付けた target でだけ置き換わる。未初期化の自動変数も baseline は `=pattern`、`EXTENDED` は `=zero` にする)。
    - (推奨) 配布する実行ファイルと共有ライブラリには、対応する toolchain で `EXTENDED` を付ける。
  - 根拠: Ergo と Ludellus-Native の CMake に hardening の定義が 0 件。ホットパスで `at()` を強制すると frame budget と衝突するので、検査はライブラリ側の hardening に任せる。
    `_FORTIFY_SOURCE`、stack protector、CFI、PIE / RELRO、`/guard:cf` の担当がどこにも無かったので、製品側の部品を持つ Lorica に一本化した
    (Revisor の Praesidium は解析用の baseline だけを持ち、製品ビルドの部品は持たない。RV-PRAESIDIUM-06)。
  - 担保: [gate — baseline の `LUDIARS_CXX_HARDENING` (debug・テスト・sanitizer の preset で ON) と CTest。release の `EXTENDED` は推奨でゲート外
    (付けた target では、Lorica が未対応の toolchain で configure を失敗させる)]
  - 関係: 新規
- **§C2.10 praesidium.json の登録と同期 — 必須**: C/C++ を含むリポはルートに `praesidium.json` を置き、新規・変更した TU を同じ PR で登録する。
  - 変更した TU の `standard` / `includes` / `defines` は、Ninja preset の `compile_commands.json` と一致させる。`defines` には次の例外がある
    (RV-PRAESIDIUM-03 の時点の一覧。正は Revisor の spec):
    - 標準ライブラリの hardening マクロ (§C2.9 の `LUDIARS_CXX_HARDENING` が出す `_GLIBCXX_ASSERTIONS`・`_LIBCPP_HARDENING_MODE=...`・`_MSVC_STL_HARDENING=1`) はそのまま書ける。
    - `_FORTIFY_SOURCE` は書いてよいが、Praesidium は解析に渡さない (解析は最適化しないので効かず、glibc が `-O0` では `#warning` にするため)。
    - 解析を止めるマクロ (`__clang_analyzer__`・`PRAESIDIUM_*`)、Revisor の `baseline.h` が綴る名前 (`_WIN32`・`__cplusplus`・`__has_include`・
      `deprecated`・`__deprecated__`・`__attribute__`・`__restrict`・`__builtin_va_list`・`__WCHAR_TYPE__`・`wchar_t`・`noexcept`・`std`)、
      Praesidium が拒否する API 名 (`gets`・`strcpy`・`strcat`・`sprintf`・`vsprintf`・`wcscpy`・`wcscat`) は書けない。書くと検査全体が未完了 (status `error`) になる。
      `_WIN32` はコンパイラが定義するので、Windows の compile_commands.json にも `-D_WIN32` は出ない。
  - リポ外の include は、コミット済みの「パス prefix → packages 名」対応表で写像する。
  - 変更したヘッダは、Praesidium がそのヘッダの言語の設定済みユニット (ヘッダがそのユニットの `includes` かユニット自身のディレクトリの下にあるもの) の設定で、
    ヘッダ自体を main file として解析する (RV-PRAESIDIUM-03)。そのようなユニットが 1 つも無いヘッダの変更は `native.configuration-required` になるので、
    ヘッダの置き場所が見えるユニットを登録しておく。`.inc` / `.def` の fragment は、それを読むユニットを通して解析される。
  - 根拠: 未登録 TU は Praesidium が fail-closed で落とす。Ergo には `praesidium.json` が無い。`Ludellus-Native/praesidium.json` は 192 件を手書きしている。
    hardening preset の define を写すと検査全体が error になっていたので、Revisor が hardening マクロを通すようにした (RV-PRAESIDIUM-03)。
  - 担保: [gate — RV-PRAESIDIUM-03 (未登録の変更 TU と、見えるユニットの無い変更ヘッダは fail-closed)。変更 TU の設定を compile_commands.json と照合する
    `praesidium-config-sync` CTest は未実装 (「未実装の担保」)]
  - 関係: 新規
- **§C2.11 Praesidium の結果の読み方 — 必須 (レビュー側)**: レビューでは少なくとも次の 4 点を確認する (全項目は `common/REVIEW_VULNERABILITY.md` の C/C++ 節)。Praesidium の pass だけを根拠に、
  メモリ安全の CWE 項目を済みにしてはならない。
  - (1) `coverage.nativeScope` が `changed` か `repository` か。
  - (2) 解析されなかったものは pass ではない: `coverage.nativeNotAnalyzed` (Objective-C/C++ のユニットとヘッダ) と、
    どのユニットもインスタンス化しないテンプレートの本体 (§C2.3)。
    host package (`praesidium.host.json` の `-isystem`) の中で終わり、経路の地点 (path note) のうち host のコードがリポのコード以上ある analyzer の report も、
    記録だけの advisory で、リポのコードの pass ではない (check の `hostReports`、件数は `coverage.nativeHostReports`。preflight の行に advisory として出る。RV-PRAESIDIUM-03)。
    ライブラリの長い経路へ短く呼び込むリポ側の欠陥もここに入るので、`hostReports` の `file`・`line`・`checker` から呼び出し側を確かめる。
    そのユニットの診断パスが読んだリポのファイルに `#line` があると、report の場所が host のヘッダに見せかけられうるので、advisory にせず
    `reason` `host-report-relocatable` で fail にする (§C9.4)。
  - (3) findings 0 件は安全の証明ではない。
  - (4) 失敗した native の検査は `reason` (と、あれば上限付きで秘密を伏せた `output`) を持つ (`praesidium.md` 冒頭): `compiler-failed` (コンパイラが 0 以外で終了した。
    クラッシュと、コンパイラ不在以外の起動の失敗は同じ reason で未完了 (status `error`))、`compiler-diagnostics` (0 で終了したが警告・エラーを出した)、`host-report-relocatable`、
    未完了になる `compiler-unavailable`・`terminated` (止められた。時間切れとは限らない)・`output-limit`。展開パスで抑制が見つかった検査と、finding の付いた
    リポのファイルを読んだために落ちた検査は `reason` を持たず、その finding が原因を示す。まずそれを読み、足りなければ Praesidium と同じパス (警告パス・展開パス・解析パス。
    RV-PRAESIDIUM-03) をローカルで回して再現する。`--analyze` だけでは driver が `-w` を足すので警告は 1 つも出ない。
  - 根拠: `Revisor/spec/feature/praesidium.md` の冒頭 (失敗した検査の `reason` / `output`) と RV-PRAESIDIUM-01 / 03。
  - 担保: [memory — `common/REVIEW_VULNERABILITY.md` の必須項目と ludiars-review の出力欄 (`latest.json` の `praesidium`。Castra の C++ harness の PR で実装)。gate (未実装) — `check-rule-ids` の対応漏れ検査 (§C9.1)。実装されるまでは memory だけ]
  - 関係: RULE_CODE「運用」(規約が表、レビューが裏) の C++ 版
- **§C2.12 シェーダと C++ の型共有 — 必須**:
  - (1) 複数のシェーダが共有する GPU struct は `shaders/include/<name>.glsl` の 1 箇所に定義し、`#include` (glslc `-I`) で使う。シェーダ間の手書きコピーは禁止。
  - (2) 対応する C++ struct には sizeof と全フィールドの `offsetof` の static_assert を書く。vec3 の後のフィールドは std430 / std140 に沿って明示的に pad する。
  - (3) GPU target をビルドする限り、シェーダの bake は必須。glslc が無ければ `FATAL_ERROR` (§C4.6 の拡張)。
  - (4) レイアウト照合に使う `spirv-cross` も、GPU target が ON のときは必須とし、見つからなければ glslc と同じく `FATAL_ERROR` にする。
  - (5) .spv は CMake の生成物として target に依存を張り、実行時の探索パスはビルド設定から渡す。
  - 根拠: `Ergo/shaders/particle_update.comp:14-36` と `particle_spawn.comp` が `struct Particle` を二重定義。C++ 側 `include/ergo/gpu_particle/particle_state.h:9-42` はオフセットがコメントの表で、検査は sizeof==64 だけ。`Ergo/CMakeLists.txt:395-416` と `Ludellus-Native/native/CMakeLists.txt:1086-1087` は glslc が無いと「SPIR-V bake skipped」の STATUS で済ませる。`sdf_mesh_bvh.h:29,39`・`avatar_sdf_pose.h:41` も sizeof だけ。
  - 担保: [gate — CTest `shader_layout_<module>` が `spirv-cross --reflect` の SSBO/UBO メンバオフセットと C++ の offsetof を照合。CMake で GPU target ON かつ glslc / spirv-cross 無しを FATAL。gate — 規則表が、`shaders/*` の GPU 型を変更したのに対応ヘッダとレイアウトテストが変更集合に無い場合を検出 (変更集合の規則なので hook は見ない。§C9.5 (1))]
  - 関係: RULE_CODE §6 (DRY)・§7.1、§C2.4 の具体化
- **§C2.13 UTF-8 の文字列とパスの境界 — 必須**:
  - (1) 内部の `std::string` は UTF-8。`std::string` と `std::filesystem::path` の相互変換は、リポに 1 つの
    `<repo>::io::path_from_utf8()` / `path_to_utf8()` (char8_t 経由) で行う。外部のパスに `std::filesystem::path(std::string)`、
    `std::filesystem::u8path`、std::string を直接渡す `std::ifstream` / `std::ofstream` / `fopen` を使わない。
  - (2) Win32 の文字列は W 系 API だけを使い、`*A` API は禁止。UTF-8 と UTF-16 の変換は 1 つの `widen` / `narrow_utf8` に集約し、
    `MB_ERR_INVALID_CHARS` を付け、戻り値 0 を Expected のエラーにする。
  - (3) パスや識別子を固定長の char 配列に snprintf で組み立てない (§C2.1 の戻り値検査はやむを得ない場合の最低条件)。
  - 根拠: `Ergo/src/io/file.cpp:14-20` の to_fs は `fs::path(p)` なので MSVC では ACP 解釈になり日本語パスが化ける (activeCodePage マニフェストは 0 件)。`src/scene/scene.cpp:133-145` は ifstream に std::string を直渡し。u8path は Ergo/src に 25 件 (C++20 で deprecated)。`Ludellus-Native/native/src/personal/utf8_path.h:10-17` と `world/riddle/riddle_progress_store.cpp:30-36` が同じ変換を重複保持。MultiByteToWideChar のラッパが 5 つ別々にあり (`render/dwrite_text_rasterizer.cpp:26` ほか)、どれも flags 0 で戻り値 0 を検査しない。
  - 担保: [hook + gate — 規則表が helper の外の `u8path\(|std::filesystem::path\(\s*\w+\s*\)|MultiByteToWideChar|WideCharToMultiByte` を検出。`-Wdeprecated-declarations` (MSVC C4996。エラー化は §C4.3)、`cert-err33-c`。CTest で一時ディレクトリ下に日本語名ディレクトリを作り、全 io helper の read / write / rename を往復]
  - 関係: RULE_CODE §12・§17 を C++ のパスへ具体化

## C3. テスト

- **§C3.1 テストフレームワーク — 必須**: Ergo と、Ergo を取り込むリポ (Ludellus-Native / AdventureCube / KuzuSurvivors) は、
  Ergo の mini-gtest を、Ergo が公開する CMake target `ergo_gtest_main` (include ディレクトリを PUBLIC で伝える。§C4.8 の改名後はその新しい名前) を
  リンクして使う。`third_party/gtest` をパスで include することや、`add_subdirectory` でパスを借りることはしない (§C4.8)。
  本家 gtest、Catch2、doctest、gmock は追加しない。足りないマクロは Ergo へ PR で追加する。
  Ergo が依存する下位ライブラリの Pictor (Ergo を取り込むと循環依存になる) は対象外とし、自リポの既存基盤を 1 つに固定して 2 つ目を足さない。
  Pictor は `cpp-rules.json` の `"disable": { "C3.1": "<理由>" }` で規則表の §C3.1 を外す (§C9.5)。
  - **Ergo を取り込まないリポ (サービス・道具・共通部品)**: テストの部品 (登録と検査のマクロ、main) は **1 リポに 1 つ** にし、2 つ目を足さない。
    - 使う部品は Lapilli の `lapilli/test/check.hpp` と `Lapilli::test_main`。新しいリポと、まだ部品が無いリポはこれを使う。
    - すでに自前の部品を 1 つ持つリポ (例: Genius・Praeforma・Memoria・Portus・Odeum) は、それを使い続けてよい。Lapilli へ移すことは求めない。
    - Lapilli を取り込まない下位の部品 (例: Lorica) は、自前の小さな部品 1 つに固定する。
    - 本家 gtest・Catch2・doctest・gmock を使わないのは同じ。すでに使っているリポ (AIFormat の `tools/` の GoogleTest) は、理由付きの抑制で 1 つに固定する。
  - mini-gtest の罠 (本家との違い): ASSERT は void 関数内でしか使えない / `EXPECT_EQ` は一時オブジェクトの寿命を延ばさない /
    `EXPECT_FLOAT_EQ` / `EXPECT_DOUBLE_EQ` は ULP ではなく絶対誤差 1e-5 / 1e-9 で比較する / `ASSERT_LT`・`ASSERT_NEAR`・`EXPECT_THROW` などが未実装。
  - 根拠: `Ergo/third_party/gtest/gtest.h` の 1 行目 (オフライン環境前提)。パスで借りている違反例は §C4.8 の根拠。
    サービスの側は、2026-12-25 に数えた 7 リポ (Augur・Cernere・Concordia・Excubitor・Nexus・Ostiarius・Revisor) が Lapilli の部品を使っている。
  - 担保: [hook + gate — 規則表が `FetchContent_Declare(googletest|Catch2|doctest)` と `#include <catch2/|<doctest/|<gmock/` を検出。
    memory — 1 リポに 1 つであること (REVIEW_QUALITY)]
  - 関係: RULE_CODE §18 の具体化
- **§C3.2 置き場所と登録 — 必須**: テストは `tests/<module>/test_<unit>.cpp` に TEST / TEST_F で書く。tests/ の下に独自の `int main` を持つテストを新しく作らない。
  Ergo を取り込まないリポは、置き場所とファイル名はそのリポの今の形にそろえ、書き方は §C3.1 で決めた部品に従う。
  - (1) **今ある独自 main は残してよい**: 書き直しを求めない。そのファイルに事例を足すことも、main を含めて直すこともできる。
    CTest に登録されていることだけを条件にする (登録の無いものは登録するか消す)。
  - (2) **新しいテストのファイル**は §C3.1 の部品で書き、main は部品のものを使う (部品が用意するマクロで main を置く形も可)。
  - (3) **main を持ってよい新しいファイル**は、テストではないものに限る: 部品の main、テストが起動する相手役のプログラム (偽のサーバーなど)、
    `tests/consumer/` と `fixtures/` の下。前の 2 つは main の直前に `// NOLINTNEXTLINE(cpp-rules-C3.2): <理由> (§C3.2)` を書く。
  新規テストと手を入れたテストは共通の CMake 関数 (例: `ergo_add_test(<name> DOMAIN <label>)`) で登録する。この関数が add_executable、main のリンク、
  baseline のリンク、add_test、LABELS をまとめて設定する。
  - 根拠: `Ergo/CMakeLists.txt` では手書きの登録が約 40 箇所で重複。`tests/packages/test_git_remote_source.cpp:25` は独自 main を持つ。
    サービスの側では、独自 main は 11 リポの 175 ファイルにあり、Actio 80・Odeum 64・Lorica 19 で大半を占める (2026-12-25)。Actio と Odeum は
    CMake の繰り返しで登録まで行っていて、登録漏れを防ぐという目的は満たしているので、書き直す手間に見合う効果が無い。
  - 担保: [hook + gate — 規則表が、新しく足した tests/ の下のファイルの `int main(` を検出 (既存のファイルの変更では報告しない)。
    memory — (1) の登録 (REVIEW_QUALITY)]
  - 関係: RULE_TEST §2 の具体化
- **§C3.3 テスト基盤が無いときは configure で止める — 必須**: `<PREFIX>_BUILD_TESTS=ON` なのに gtest や必須の依存が見つからないときは `FATAL_ERROR` にする。
  WARNING を出してテスト target を作らずに済ませる書き方は禁止。利用者が明示的に OFF にした場合のスキップは許す。ctest には常に `--no-tests=error` を付ける。
  - 根拠: `Ludellus-Native/native/CMakeLists.txt` の 155・293・323・353・440・567・779・1371 行がテストを黙って落とす。手本は `Ergo/CMakeLists.txt:117-119` の "No silent fallback"。
  - 担保: [gate — CMake と ctest]
  - 関係: RULE_CODE §7.1 の具体化
- **§C3.4 Revisor への登録テスト — 必須**: **C++ リポはビルド・テスト用の GitHub Actions workflow (ci.yml など) を置かず、検証は Revisor の登録テストで回す**
  (RULE_TEST §1 の再確認)。AIFormat の `harness-checks.yml` は、決定的チェックの廃止 (2026-12-16) に伴い何も検査しない (呼び出し元を壊さないために残している)。
  次の 4 件を `kinds` 付きで登録し、登録後に読み戻して確認する。
  - `cpp-format` [code, test, config] — §C9.3 の `git clang-format` (C/C++ の拡張子に限る) を merge-base に掛け、出力が空なら pass
  - `cpp-tidy` [code, test, config] — §C9.3 の clang-tidy-diff (C/C++ の拡張子に限る) を merge-base からの diff に掛ける (LLVM 19、リポの `.clang-tidy`、verify preset の `compile_commands.json`)
  - `cpp-build-policy` `always: true` — 規則表を merge-base の diff に適用 (§C9.5)。diff への正規表現適用だけで軽く、`CMakeLists.txt` だけの変更も拾える
  - `ctest` [code, test, config, infra] — `cmake --preset verify` → build → `ctest --preset verify --output-on-failure --no-tests=error`
  - §C3.7 の sanitizer preset は別ビルドツリーを要するので、上の 4 件とは別に `ctest-asan-ubsan` [code, test, config, infra] として追加登録する
    (`cmake --preset asan-ubsan` → build → `ctest --preset asan-ubsan -LE gpu --output-on-failure --no-tests=error`)。
  - Revisor は `CMakeLists.txt` と `*.cmake` をビルド定義として infra、シェーダを code、`CMakePresets.json` とツール設定 (`.clang-format` / `.clang-tidy` /
    `praesidium.json` / `cpp-rules.json`) を config に分類する (`Revisor/src/change-classification.mjs`)。上の `kinds` はこれに合わせて固定している
    (`CMakeLists.txt` だけの変更でも `ctest` が選ばれる)。
  - ctest をモジュール単位に絞るのは、`cmake --graphviz` か Anatomia の依存グラフで、変更 target に推移的に依存する全 target の LABELS を含める場合に限る。
  - 根拠: Ergo の add_test は 54 件、LABELS は 0 件。`Revisor/spec/tasks/2026-09-01-registered-test-kinds-rollout.md`。
  - 担保: [gate — Revisor の登録テスト]
  - 関係: RULE_TEST §1・§4 の具体化
- **§C3.5 concept は両側からテストする — 必須**: 公開ヘッダで concept を定義・変更する PR では、`tests/<module>/test_<module>_concepts.cpp` に
  満たす例 `static_assert(C<T>)` と満たさない例 `static_assert(!C<T>)` を書く。満たさない例には境界になる型 (bool、char、ポインタ、参照、該当しない struct) を
  1 つ以上含める。新規・変更した constexpr 関数は、境界値 (0、型の最小値、型の最大値) と通常値を 1 つずつ static_assert で確かめる。
  - 根拠: Ergo/tests の static_assert は 0 件。`include/ergo/math/concepts.h:21` の `Arithmetic` は bool を受け付けてしまう。
  - 担保: [gate — static_assert のコンパイル、規則表が concepts.h の変更に対応テストが diff に無い場合を検出 (変更集合の規則なので hook は見ない。§C9.5 (1))]
  - 関係: RULE_TEST §2 (公開 API の契約テスト) の具体化
- **§C3.6 ヘッダの自己完結性とインスタンス化の検査 — 必須**: 新規・変更した公開ヘッダは `FILE_SET HEADERS` で宣言し、verify preset で
  `VERIFY_INTERFACE_HEADER_SETS ON` と `all_verify_interface_header_sets` をビルドする。このため C++ リポの `cmake_minimum_required` は **3.24 以上** とする。
  既存の違反ヘッダは除外リストに載せ、変更したときに外す。ヘッダだけで完結するテンプレートには、§C3.5 の満たす例と同じ型で明示的インスタンス化を 1 つ以上置いたテスト TU を置く
  (ビルドの警告と全域の Praesidium 解析が本体を検査できるようにする補完。変更範囲の解析では、そのテスト TU が変更集合に入らない限り本体は解析されない)。
  - 根拠: Praesidium は変更ヘッダを main file として解析するが、関数テンプレートの本体は解析するユニットがインスタンス化した箇所でしか解析しない (RV-PRAESIDIUM-03)。
    代わりに生成 TU 方式を自作すると保守負担が増える。
  - 担保: [gate — CMake 3.24+ と CTest]
  - 関係: RULE_CODE §2 の具体化
- **§C3.7 sanitizer の preset — 必須**: C++ リポは `asan-ubsan` preset を持つ。
  - clang / gcc: `-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer`。
  - MSVC: `/fsanitize=address` だけを使い、/RTC・/ZI・/INCREMENTAL を外す。MSVC では UB を検査していないことを検証結果に書く。
  - GPU やデバイスを要するテストは LABELS `gpu` を付けて除外する。
  - `asan-ubsan` preset の test 環境に `ASAN_OPTIONS=detect_stack_use_after_return=1` を置く (§C6.5)。
  - thread / atomic / mutex を変更する PR は、clang のホストで `tsan` preset (`-L concurrency`) も実行する。clang のホストが無い場合は、未実行であることを PR 説明に書く。
  - 誤検知は理由と Issue 番号を書いた suppression ファイルで抑える。`no_sanitize` 属性は使わない。
  - 根拠: `praesidium.md` の RV-PRAESIDIUM-03 は "sanitizers remain complementary"。Ergo の CMakePresets.json に sanitizer の preset が無い。
  - 担保: [gate — `ctest --preset asan-ubsan -LE gpu` を `ctest-asan-ubsan` [code, test, config, infra] として登録 (§C3.4)]
  - 関係: RULE_TEST §1 の具体化
- **§C3.8 デコーダには fuzz とコーパス回帰を付ける — 必須**: 新規・変更するデコーダ (音声、JSON、wire、シーン、セーブ。パスかファイル名が規則表と同じ正規表現
  `decoder|parser|codec|protocol|deserial|reader|save|(scene|asset)_?loader` に一致するもの。§C1.8 の実行時ロード `*_loader.cpp` は対象外) には、同じ PR で `fuzz/<module>/fuzz_<target>.cpp` (`LLVMFuzzerTestOneInput`) とシードコーパスを用意する。
  - コーパスは libFuzzer が無い環境でも全件を流す CTest `fuzz_corpus_<target>` (LABELS `sanitize`) として常に回す。例外の送出もクラッシュと同じく失敗とする (§C5.2)。
  - クラッシュした入力はコーパスに追加する。libFuzzer による本番実行は clang のホストで任意に行う。
  - 根拠: `Ergo/src/sound/audio_decoder.cpp:81-115` はチャンクサイズを検証していない。fuzz/ ディレクトリは存在しない。
  - 担保: [gate — CTest、規則表が上記パスの変更にハーネスが無い場合を検出 (変更集合の規則なので hook は見ない。§C9.5 (1))]
  - 関係: RULE_TEST §3 の具体化
- **§C3.9 consumer のリンクテスト — 必須**: ホストに add_subdirectory で取り込まれるライブラリは `tests/consumer/` に最小のホストを置く。
  このホストは公開 target を全部リンクし、公開ヘッダを全部 include した TU をビルドする。`ctest --build-and-test` として登録する。
  §C4.10 の ODR 検査 (片方の TU だけ設定マクロを変えた 2 TU をリンクし、未定義シンボルか `detect_mismatch` で失敗することを確かめる) もここで行う。
  担保できるのは CMake レベルの整合 (target 名、include の伝播、定義、/utf-8、標準) だけで、実ホストのリンクはホスト側の pin 更新 PR で確かめる。
  - 根拠: `Ergo/spec/setup/build-cpp.md:127-128` に「/utf-8 が consumer に伝播しない」罠。KuzuSurvivors でリンクに失敗した前例。
  - 担保: [gate — consumer リンクテストを `kinds` [code, config, infra] で登録 (§C3.4)]
  - 関係: RULE_TEST §2 (consumer のリンクテスト) の具体化
- **§C3.10 GPU や外部 SDK の分離 — 必須**: テストの preset では外部 SDK のバックエンドを明示的に指定し、`auto` で黙って dummy に縮退した状態で green にしない。
  実デバイスを要するテストは LABELS `gpu` か `device` を付け、デバイスのある環境用の別ケースとして登録する。そのケースではデバイスが無いことを skip による成功にしない。
  - 根拠: `Ergo/CMakeLists.txt:71` は `ERGO_AUDIO_BACKEND auto`。手本は `tests/render/test_render_backend.cpp` (KD-MOB-001)。
  - 担保: [gate — preset と LABELS]
  - 関係: RULE_CODE §7.1 の具体化
- **§C3.11 決定性のテスト — 必須**:
  - §C7.2 の対象層は、固定 seed または偽の時計で 2 回実行し、結果が一致することを assert する。
  - §C7.4 に準拠した層は、固定 seed のゴールデン出力を MSVC / libc++ / libstdc++ の各ビルドで **bit 一致** で照合する。許容誤差付きに緩めることは禁止し、不一致は §C7.4 違反としてコードを直す。
  - SIMD を持つ関数は、同じ入力 (n%4 の端数を含む) で SIMD 経路と scalar 経路を `memcmp` で比較する。両経路は §C4.10 の inline namespace (`simd_v1` / `scalar_v1`) で同じビルドに共存させ、テストから直接呼ぶ。
    設定マクロを TU 単位で `-D` 上書きした別 target は作らない (§C4.10 が禁止する形になるため)。
  - 根拠: RULE_TEST の「リプレイ」は決定性が前提。`Ergo/include/ergo/math/batch.h:14` は bit 一致を宣言しているが検査が無い。
  - 担保: [gate — CTest]
  - 関係: RULE_CODE §16 の具体化
- **§C3.12 Augur の扱い — 必須** (2026-12-25 に C++ の登録を許可): 受け入れ条件 (acceptance criterion) が動いているときに守られたかを**記録する**契約は、
  C++ の関数も `augur.contracts.json` に登録し、Augur の `contract-wrap` で差し込む。
  - (1) **§C5.9 の Lorica の契約との分担** (2026-12-31 に改定): 条件は Lorica の契約で 1 回だけ書き、Augur はそれを観測する。止めるか記録するかは、
    条件の書き方ではなく評価方式と使い道で決める。ファイルの形は [FORMAT_CONTRACT.md](../FORMAT_CONTRACT.md) に従う。
    Augur がこの形を読めるようになるまでは、観測が要る受け入れ条件だけを今の形 (`<name>.contract.hpp` の `augur::predicates`) で登録し、
    同じ条件を Lorica 側に書かない。型で表せる契約は、どちらより先に §C1 の concept と `static_assert` で表す。
  - (2) **差し込みは道具に任せる**: `augur inject apply --rule contract-wrap` が書いた行 (`augur-inject` の印が付く) と、`augur contracts runtime sync` が写した
    `contract_runtime.hpp` は手で直さない。直すときは Augur の雛形を直して写し直す。写しは Augur が正本を持つので、§C8.2 の「同じ役割のものを作らない」には当たらない。
  - (3) **今の形の条件の関数**は `<name>.contract.hpp` に置き、副作用を書かない (観測するだけで、止めない・値を変えない)。
  - (4) **差し込めない関数**: 本体の無い宣言、コンストラクタとデストラクタ、`constexpr` / `consteval`、coroutine、可変長引数とパラメータパック、名前の無い引数、
    後置の戻り値型が無い `auto`。これらは登録せず、中の処理を普通の関数に切り出して登録するか、gtest の契約テストで確かめる。
  - (5) **「Augur 契約済み」と報告してよいのは**、`augur inject check --strict` で差し込み済み、かつ `augur contracts report` でその契約が
    観測されている (`covered`) ときだけ。登録しただけ、または未観測 (`uncovered`) のものは、そのとおりに書く。
  - テスト計画 (augur plan と Anatomia の test-suggestions) は C++ でも使う。
  - 根拠: Augur の C++ 版が C++ の関数への差し込みと実行時の部品 (`templates/contract-runtime/contract-runtime.hpp`) を持ち、2026-12-25 の点検で Actio・Ostiarius・Odeum・
    Genius・Portus・Vestigium が C++ の契約を登録済みだった。以前の「TS/JS 専用」は、TypeScript compiler API だけで動いていた頃の制限。
  - 担保: [gate — `augur contracts lint`・`augur inject check --strict`・`augur contracts runtime check` (各リポの登録テスト)。memory — (1) の分担 (REVIEW_QUALITY)]
  - 関係: §C5.9 (値の契約) の補完。RULE_TEST §2 の具体化

## C4. ビルド基盤・ツールチェイン

- **§C4.1 標準は C++23 を下限とする — 必須**: 自リポの C++ target は **C++23 以上** でコンパイルし、拡張は OFF にする (2026-12-21 決定、2026-12-24 に「C++23 以上を使う」と再指示)。
  いま選べるのは C++23 だけで、それより新しい標準は、想定コンパイラ (§C4.11) の両方で使えると確かめてから許可値に足す。
  C++23 で入った個々の機能を使ってよいかは、§C1.7 の採否表で管理する (コンパイルを C++23 にすることと、C++23 の機能を使ってよいことは別)。
  - 標準は `ludiars_cxx_usage` が `target_compile_features(INTERFACE cxx_std_<N>)` で付与し、PUBLIC リンクで consumer まで伝播させる。
    target ごとの `set_target_properties(... CXX_STANDARD)` や `cxx_std_*` は禁止。`LUDIARS_CXX_STANDARD` の許可値は 23 だけで、既定も 23
    (C++26 を許可すると決めたときに値を足す。指定方法は `cpp/README.md`)。
  - 同一ビルドに複数の LUDIARS リポが入るとき、baseline target は最上位で一度だけ定義されて共用され、標準は最上位の指定で決まる。
  - MSVC 19.52+ では、Lorica を取り込むと `cxx_std_23` の切り替えが CMake の `/std:c++latest` (C++26 の草案機能も有効) から ISO の `/std:c++23` に変わる。
    変わるのは `find_package(Lorica)` を呼んだディレクトリとその後に追加する配下だけ (`LoricaInject.cmake` ではビルド全体。Lorica の SPEC-LR-CXX23) なので、
    `find_package(Lorica)` を使うときは、最上位の `CMakeLists.txt` のディレクトリスコープで `add_subdirectory` より前に呼ぶ。
    ほかの場所で呼ぶと、1 つのビルドに `/std:c++23` の TU と `/std:c++latest` の TU が混ざる。
  - 下位ライブラリ (Ergo / Pictor) を C++23 に上げる PR は、そのライブラリを取り込む全ホスト (Ludellus-Native / AdventureCube / KuzuSurvivors) の
    pin 更新 PR と同時に出す (ホストの最上位が baseline を include していなければ、ホスト側でも include する)。C++20 と C++23 の両方でビルドできることを
    確かめる二重の verify preset (旧 `verify-cxx23`) は置かない。
  - 根拠: `Ergo/CMakeLists.txt:4` は C++17 で、686・715・1051・1099 行がそれぞれ別の方式で 20 に上げている。CXX_STANDARD プロパティは consumer に伝播しないので、`concepts.h` を include した C++17 のホストが壊れる。
    C++23 を下限にするのは、§C5.9 の契約を C++26 の言語の契約へ移す前段として標準を揃えるため (C++26 の契約は clang でも MSVC でもまだコンパイルできない)。
    AIFormat の `tools/` は clang 18 + libstdc++ 13 (Praesidium の検査ホストと同じ組) と gcc 13 の C++23 で、全テストが通ることを確かめた。
  - 担保: [hook + gate — 規則表の `CXX_STANDARD [0-9]+` と target の `cxx_std_*`。gate — CMake configure での検査 (`ludiars_cxx_check_targets`) と、許可値以外の `LUDIARS_CXX_STANDARD` の FATAL_ERROR]
  - 関係: RULE_TECH_STACK の補完
- **§C4.2 共通設定を 2 つの baseline target に集める — 必須**: 各リポは `cpp/LudiarsCxxBaseline.cmake` の同期コピーを include し、次の 2 つをリンクする。
  - (a) `ludiars_cxx_usage`: 全 target が **PUBLIC** でリンクする。consumer にも必要な使用要件だけを持つ (標準、MSVC の `/utf-8 /Zc:__cplusplus`、§C7.4 の fp フラグ、
    `LUDIARS_CXX_HARDENING=ON` のときの §C2.9 の hardening と §C2.8 の pattern 初期化)。
  - (b) `ludiars_cxx_warnings`: 全 target が **PRIVATE** でリンクする。警告 (§C4.3)、`NOMINMAX`、`WIN32_LEAN_AND_MEAN` を持つ。
  - §C2.9 の hardening は (b) の PRIVATE には置かず、ビルド全体に同じ値で付ける (§C4.10。target ごとに付けると、付いていない TU と同じ inline 関数が混ざる)。
    baseline は (a) と、baseline を include したディレクトリ以下に付けるので、トップの `CMakeLists.txt` で `project()` の直後、`add_subdirectory` と target の定義より前に include する (`cpp/README.md`)。
  - 禁止: target ごとの `/utf-8`、ソース内の `#define NOMINMAX`、ライブラリでの `CMAKE_MSVC_RUNTIME_LIBRARY` 設定、`_USE_MATH_DEFINES` の配布。
  - `/permissive-` と `/Zc:preprocessor` は opt-in。
  - リンク有無の検査 (`cmake_language(DEFER)`) は自リポの target だけを対象にし、移行期間中は WARNING、移行完了後は FATAL_ERROR にする。
  - 根拠: Ergo では `/utf-8` が 36 行あり PUBLIC と PRIVATE が混在。`ergo_render` の PUBLIC /utf-8 (CMakeLists.txt:721) は consumer への伝播対策で、Ergo/include の非 ASCII 公開ヘッダは 151 件あるので usage target で一般化する。ergo_bind には /utf-8 が無いのに `src/bind/variable_registry.h:45` に非 ASCII がある。`NOMINMAX` の #define が 8 ファイルに重複。
  - 担保: [hook + gate — 規則表の target 個別 `/utf-8`、ソース内の `#define NOMINMAX|WIN32_LEAN_AND_MEAN`、PUBLIC / INTERFACE の `_USE_MATH_DEFINES`。gate — CMake configure (`ludiars_cxx_check_targets` の DEFER)]
  - 関係: RULE_CODE §17 の「個別付与」を置き換える
- **§C4.3 警告 — 必須**: `ludiars_cxx_warnings` の警告は次のとおり。正確な一覧は `cpp/LudiarsCxxBaseline.cmake` を正とし、本書の各 §C が要求するフラグはすべてここに含める。
  - clang / gcc: `-Wall -Wextra -Wformat=2 -Wvla -Wnull-dereference -Wnon-virtual-dtor -Wsign-compare`。Praesidium の警告パスが有効にする警告
    (Revisor `src/praesidium/native-baseline.mjs` の `NATIVE_WARNINGS`) をすべて含め、§C1.5・§C2.7 の分を足す。
    clang では `-Wthread-safety` (§C6.6)・`-Wdangling-gsl` (§C6.5)・`-Wreorder-init-list` (§C8.3)。
  - MSVC: `/W4 /w44265 /w44774 /w44062` (§C1.5・§C2.1、enum の switch 網羅)。clang-cl は MSVC 列に従い、clang 専用の警告も `/clang:` で付ける。
    clang-cl は `/w44774` / `/we4774` を黙って無視するので、§C2.1 の書式文字列の検査 (`-Wformat=2` とそのエラー化) も `/clang:` で付ける。
  - §C1.3・§C1.5・§C2.1・§C2.13・§C5.1・§C6.5・§C6.6・§C8.3 が挙げる個別のエラー化 (`-Werror=return-type` 等、MSVC の `/we4715` 等) を含め、
    **エラー化は `LUDIARS_CXX_WARNINGS_AS_ERRORS` に従う**。verify preset では ON、add_subdirectory で取り込むホストの既定では OFF。
    (個別の `-Werror=` を常時有効にすると、新しいコンパイラを使うホストのビルドを壊すため。ゲートは verify preset で担保する。)
  - 全警告をエラー化する target はリポごとの「準拠 target 一覧」(= baseline の `ludiars_cxx_mark_warnings_compliant` を付けた target) で管理する。
    新規 target は最初から一覧に載せ、一覧から外すことは禁止 (ラチェット)。
  - 非推奨 (`-Wdeprecated-declarations` / MSVC C4996) のエラー化も、準拠 target 一覧の target にだけ付ける。準拠前の target には、MSVC が C4996 を出す CRT 関数
    (`strcpy` など) の既存の呼び出しが残りうるので、一律にエラー化すると移行が止まる。製品側で `strcpy` などを非推奨にする Lorica の
    `lorica_deprecate_unsafe_apis(<target>)` (その target の非推奨をすべてエラーにする) も、準拠 target にだけ付ける。
  - 厳しい警告セット (`-Wshadow -Wconversion -Wsign-conversion`) は opt-in (`ludiars_cxx_enable_strict_warnings`。§C2.6 の境界層では必須)。third_party は SYSTEM include にする。
  - 警告フラグを `ludiars_cxx_usage` や PUBLIC / INTERFACE で伝播させることは禁止。
  - 根拠: Praesidium の警告パスは変更 TU と変更ヘッダを `-Werror` 付きで検査する (RV-PRAESIDIUM-03) のに、製品側の警告設定は `Ergo/CMakeLists.txt:263-267` だけなので、
    Revisor で初めて落ちる。
  - 担保: [gate — verify preset]
  - 関係: 新規
- **§C4.4 preset と compile_commands — 必須**: CMakePresets.json に Ninja の `ninja-dev` と `verify` を置き、`CMAKE_EXPORT_COMPILE_COMMANDS ON` にする。
  clang-tidy、Praesidium の照合、Anatomia の入力は、この compile_commands.json に限る。Android / iOS を対象に宣言したリポ (Ergo、Pictor) は、
  `android-ndk` / `ios` の configure preset をホスト条件付きで持つ。
  - 根拠: Ergo の preset は vs2022・xcode・ci-packages だけで、VS ジェネレータは compile_commands を出さない。KD-MOB-001 は「モバイルで黙って Vulkan-free に落ちる」事故。
  - 担保: [gate — `cmake --list-presets` の検査]
  - 関係: 新規
- **§C4.5 target ベースの CMake — 必須**: `file(GLOB)` でソースを集めること、ディレクトリスコープの `add_compile_options` / `include_directories` / `link_libraries` は禁止 (baseline は例外)。
  PUBLIC は、公開ヘッダに型やマクロが現れる依存に限る。
  - 根拠: `Ergo/CMakeLists.txt:710` は GLOB なので Praesidium の登録対象を列挙できない。`:150-152` の ergo_log と `:352` の `_USE_MATH_DEFINES` は不要に PUBLIC。手本は `:125` の curl PRIVATE。
  - 担保: [hook + gate — 規則表が GLOB とディレクトリスコープのコマンドを検出、§C3.9 で確認]
  - 関係: RULE_CODE §3 の具体化
- **§C4.6 option の扱い — 必須**: 利用者が明示的に ON にした option の前提が欠けているときは FATAL_ERROR にする。自分の option を `CACHE ... FORCE` で OFF に下げることは禁止。
  - 切り替え先が stub / dummy になる **バックエンド選択** の変数は既定値を持たない。未指定、または SDK が無いときは FATAL_ERROR。
  - 付加機能 (OpenCV がある場合だけ有効になる機能など) に限り三値の `AUTO` を許す。自動で無効になったときは STATUS を出し、公開定義マクロで観測できるようにする。
  - ビルドに含めた GPU target のシェーダ bake は付加機能ではない (§C2.12)。
  - 新規の option は `<PREFIX>_BUILD_*` / `_WITH_*` / `_ENABLE_*`。既存の option は改名しない。既存の `ERGO_AUDIO_BACKEND` は Issue を立てて移行し、ホストの preset にも同時に指定を足す。
  - 根拠: `Ludellus-Native/native/CMakeLists.txt:260,699` は FORCE で OFF にする。`Ergo/CMakeLists.txt:531-553` は dummy に黙って縮退する。手本は `:117-119`。
  - 担保: [hook + gate — CMake、規則表の `CACHE BOOL "" FORCE`]
  - 関係: RULE_CODE §7.1 の具体化
- **§C4.7 公開ヘッダと非公開ヘッダの境界 — 必須**: 他リポに公開してよいのは `include/<proj>/<mod>/` だけ。他リポの `src/` を `target_include_directories` に足すことは禁止。
  必要なときは提供側のリポで公開ヘッダへ昇格させる PR を先に出す。
  - 根拠: `Ludellus-Native/native/CMakeLists.txt:710` は Ergo の非公開ヘッダ `src/bind/ws_client.h` を直接使っている。
  - 担保: [hook + gate — 規則表の `${<Repo>_SOURCE_DIR}/src` と `../<Repo>/src`。gate — §C4.2 と同じ DEFER で自リポ target の INCLUDE_DIRECTORIES を走査する (§C4.2 と同じく、移行期間中は WARNING、移行完了後は FATAL_ERROR。`ludiars_cxx_check_targets` の MODE)]
  - 関係: RULE_CODE §3 の具体化
- **§C4.8 third_party の 2 区分 — 必須**: header-only のライブラリは追跡ファイルとして同梱せず、git submodule か、ホストに入れたパッケージ
  (CMake では SYSTEM include、Praesidium では `praesidium.json` の `packages` を管理者の `praesidium.host.json` が `-isystem` に写す) で取り込み、
  LICENSE・上流の版・THIRD_PARTY_NOTICES の記載を揃える。submodule を `includes` で渡すと `-I` になり、そのライブラリの警告も Praesidium の警告パスで fail になるので、
  警告を出すライブラリはホストパッケージにする。
  コンパイルが必要なライブラリは `dependencies.cmake` で SHA かタグを固定して取得する。他リポの third_party やソースツリーをパスで借りること、
  上流の名前を名乗る互換実装や stub を新しく置くことは禁止。既存のもの (Ergo の mini-gtest、Ludellus-Native の httplib stub) は改名と NOTICES の訂正を是正タスクにする。
  - 根拠: Praesidium の字句規則は追跡ファイルを (third_party も含めて) リポ全体で検査し、submodule の中身は辿らない (RV-PRAESIDIUM-01)。追跡ファイルとして置いた
    header-only ライブラリの抑止 pragma (§C9.4) はそのリポの全 PR を止める (nlohmann/json の単一ヘッダだけで 82 行)。
    `Ludellus-Native/native/CMakeLists.txt:89-100` は Ergo の gtest を、`:983-988` は Pictor の stb を借りている。`:736` は httplib の stub。
  - 担保: [gate — Ergo package hub の STRICT 検査に追加、NOTICES の照合]
  - 関係: RULE_CODE §18 の具体化
- **§C4.9 プラットフォーム分岐 — 必須**: 公開ヘッダに OS 判定マクロや `<windows.h>` 等の OS SDK ヘッダを書くことは禁止。
  - .cpp で OS ごとに分岐するときは対応プラットフォームを列挙し、最後を `#else` + `#error` で終える。中身の無い stub や no-op で黙って縮退しない。
  - 1 つの .cpp にプラットフォーム条件の `#if` が 3 箇所以上あるときは `<name>_win.cpp` / `<name>_posix.cpp` に分割し、CMake でソースを選ぶ。
  - 根拠: 15 ファイルが本体に #ifdef を混ぜている (`Ergo/src/custos/http_server.cpp` に 5 箇所、`Ludellus-Native/native/src/input/mediapipe_hand_source.cpp` に 6 箇所)。分割の手本は `Ludellus-Native/native/src/http/winhttp_client.cpp`。
  - 担保: [hook + gate — 規則表が include/ 内の OS マクロとファイルごとの #if の数を検出。§C4.4 のモバイル configure]
  - 関係: RULE_CODE §7.1 の具体化
- **§C4.10 ヘッダの設定マクロと ODR — 必須**: 公開ヘッダの inline 実装やテンプレート本体を変えるマクロ (ISA の選択、機能のトグル) は、
  CMake の option から、ライブラリ target の PUBLIC `target_compile_definitions` だけで定義する。
  - ヘッダ内の `#ifndef X` / `#define X` による既定値の付与と、TU 単位・consumer 単位の `-D` による上書きは禁止。
  - TU ごとに切り替えたい分岐は .cpp に移すか、inline namespace (`simd_v1` / `scalar_v1`) で別シンボルにする。
  - 設定マクロを持つ公開ヘッダは、設定値を名前に埋めた extern シンボル (例: `ergo_math_simd_cfg_<値>`) を参照する inline 変数を置き、
    ライブラリの .cpp だけがそのシンボルを定義する。MSVC では `#pragma detect_mismatch("ERGO_MATH_SIMD", "<値>")` を併用する
    (inline 関数の本体の違いはリンカが黙って片方を選ぶので、名前の違いでリンクを失敗させる)。
  - 標準ライブラリの hardening マクロ (`_GLIBCXX_ASSERTIONS`・`_LIBCPP_HARDENING_MODE`・`_MSVC_STL_HARDENING`・`_MSVC_STL_DESTRUCTOR_TOMBSTONES`。
    §C2.9 の baseline の `LUDIARS_CXX_HARDENING` と、Lorica の profile (Linux では基本 profile も、MSVC では `EXTENDED`) が付けるもの) も、
    1 つの実行ファイル・共有ライブラリにリンクする全 TU で同じ値にする。target ごと・TU ごとに付け外ししない
    (値の違う TU が混ざると、`std::vector::operator[]` などの同名の inline 関数が 2 種類でき、リンカが検査の無いほうを残しうる)。
    Lorica はこれらを target ごとに付けて前の定義を置き換えるので、Lorica の profile はリンクする全 target に同じ profile で付け、
    `LUDIARS_CXX_HARDENING` と同じ preset では使わない (§C2.9)。
  - 根拠: `Ergo/include/ergo/math/batch.h:11-12` は「-DERGO_MATH_SIMD=0 で scalar を強制」と案内し、:28-34 でヘッダ内に既定値を付与する。`ERGO_MATH_SIMD` に CMake option が無い。add_f32・madd_f32・dot_f32 等は全て inline で本体が #if で切り替わる (:50,71,92,113,173) ので、ホストが一部の TU にだけ -D を付けると同名 inline 関数が 2 種類でき、リンカが黙って片方を選ぶ。
    hardening も同じで、`_GLIBCXX_ASSERTIONS` を付けた TU と付けていない TU を g++ 13 / clang++ 18 の `-O0` でリンクすると、付けていない TU を先にリンクした場合に、
    付けた TU の `std::vector` の範囲外読み出しが止まらなかった。
  - 担保: [hook + gate — 規則表が `include/` に追加された `#ifndef X` 直後の `#define X` を検出する (`#pragma once` 前提。インクルードガード風の名前 (`_H` / `_HPP` / `_INCLUDED` 等) は除外。`prefix` を設定したリポでは `<PREFIX>_` のマクロに限り、未設定なら全マクロが対象)。gate — §C3.9 の 2 TU リンク検査 (未定義シンボルか detect_mismatch で失敗することを確かめる)。hardening マクロは §C2.9 の付け方 (ビルド全体) で揃え、混在はレビューで確かめる]
  - 関係: RULE_CODE §7.1「設定の一元化」を ODR へ具体化
- **§C4.11 想定するコンパイラは clang と MSVC — 必須** (2026-12-24 指示): C++ のコードは **clang と MSVC (cl.exe) の両方** でビルドでき、
  テストが通るように書く。
  - clang は LLVM の clang (Windows の clang-cl を含む)・Apple clang・Android NDK の clang を指す。§C1.7 の 4 toolchain はどれもこの 2 系統に入る。
  - 片方でしか通らない書き方をしない。コンパイラ固有の拡張・属性・組み込み関数は、§C8.2 の共通マクロか `#if` の分岐に閉じ、clang と MSVC の両方の分岐を書く。
    MSVC 互換の clang は `_MSC_VER` も定義するので、コンパイラを見分けるときは `__clang__` を先に見る。
  - GCC は想定に含めない (GCC でビルドできることを求めない)。GCC でも通る書き方を妨げるものではなく、baseline の GCC 向けの設定は残す。
  - 根拠: 2026-12-24 のユーザ指示。
  - 担保: [memory — 本文とレビュー。clang と MSVC の両方で verify を回す登録テストは未実装 (「未実装の担保」)]
  - 関係: §C1.7 (4 toolchain)・§C4.9 (プラットフォーム分岐) の補完

## C5. 失敗の型と例外の境界

**方針: 回復できる失敗は `[[nodiscard]]` 付きの `Expected` で返し、新しく書く API では例外を失敗の通知に使わない。**
理由: (1) C・JNI・Vulkan・FMOD のコールバック境界を例外が越えると UB か terminate になる。(2) 不正パケットを毎 tick 受ける経路で例外を投げると DoS の入口になる。
(3) 戻り値の破棄はコンパイラで検出できるが、例外の伝播経路は AI に追わせられない。(4) モジュールごとに選ばせると統一されない。
`-fno-exceptions` は、STL や third_party があるので要求しない。

- **§C5.1 Expected で返す — 必須**: 新規・シグネチャを変更する公開 API のうち失敗しうるものは `Expected<T, <Module>Error>` を返す。
  - エラー型は `enum class <Module>Error : std::uint8_t` とし、同じヘッダに `to_string()` を置く。
  - 禁止: bool と out 引数、`std::string* err`、`last_error_`、センチネル値、「もっともらしい値」での失敗通知。
  - `std::optional` は理由の無い「値が無い」を表すときだけ使う。
  - **Expected の実装**: リポに 1 つだけ置く。Ergo とその consumer は ergo_common の **自前の最小実装** `include/ergo/common/expected.h` を使い、`tl::expected` は同梱しない。
    Ergo が依存する下位ライブラリの Pictor (Ergo を取り込むと循環依存になる) は自リポに同じ形の 1 実装を置く。
  - **自前実装は `std::expected` (C++23) の API の部分集合に限る**。std::expected に無いメンバ・関数・暗黙変換を足さない。
    std::expected と同じ意味で動くことを確かめる契約テスト `test_common_expected` を置く (alias を有効にした後は、同じテストが alias を通ることを確かめる)。
  - **`std::expected` を使うリポ**: §C1.7 の条件 (そのリポをビルド・検査する組の全部で `__cpp_lib_expected` が定義される) を満たすリポは、自前実装を置かずに
    `std::expected` をそのまま使ってよい。そのリポでは `std::expected` が「1 つだけの実装」で、自前の `Expected` を混ぜない。
    configure で `__cpp_lib_expected` を調べ、無ければ理由を書いて `FATAL_ERROR` にする (古い clang で、型が無いという大量のエラーになるのを防ぐ)。
  - **`std::expected` への alias** (Ergo とその consumer): Ergo を取り込む構成の全部 (4 toolchain) が §C1.7 の条件を満たすまでは、
    alias にせず自前実装を使う (標準は C++23 だが、ライブラリ機能の有無は §C1.7 の表で別に管理する)。Praesidium の検査ホスト (clang 18 + libstdc++ 13) では `-std=c++23` でも `__cpp_lib_expected` が
    定義されない (libstdc++ 13 は `__cpp_concepts >= 202002L` を要し、clang 18 は 201907L)。製品ビルドが alias を選んだ定義を §C2.10 で `praesidium.json` に写すと、
    下の `#error` で解析が全ユニット失敗するため。
    条件を満たした後は、 `Expected` を `std::expected` の alias にする。ただし判定は TU ごとに行わず、
    configure 時に baseline の標準で 1 回だけ判定し、ergo_common の PUBLIC 定義 (§C4.10) としてビルド全体に配る。ヘッダは「定義が alias を指すのに
    `__cpp_lib_expected` が無い」場合を `#error` にする。(TU ごとに判定すると、`__cpp_lib_expected` の有無が違う TU で `Expected` の実体が分かれ、§C4.10 の ODR 違反になるため。)
  - 根拠: 手本は `Ergo/include/ergo/render/render_backend.h:44`。悪い例は `audio/audio_engine.h:41,53`、`io/file.h:24,27`、`math/mat.h:106-110` (特異行列で零行列を返す)。bool と out 引数の組は 131 件、`std::string* err` は 116 件。
  - 担保: [hook + gate — 規則表の `std::string\s*\*\s*\w*err`。gate — Expected を返す関数宣言に `[[nodiscard]]` を必須とする (§C5.4。型への付与は alias モードの `std::expected` では効かないので、関数側で担保する。自前実装の型宣言への `[[nodiscard]]` は alias にする前の補助として残す)。clang-tidy `bugprone-unused-return-value` の `CheckedReturnTypes` に `^::std::expected$` と `^::<repo>::Expected$` を入れる。`-Wunused-result` (MSVC C4834。エラー化は §C4.3)]
  - 関係: RULE_CODE §7 の具体化
- **§C5.2 外部由来の入力のデコードでは例外を投げない — 必須**: ネットワーク・ファイル・設定のパーサの公開入口は `noexcept` にして Expected を返す (§C5.3 の境界に含める)。
  例外を投げうる STL や third_party の呼び出しは、型の分かる例外を型指定の catch で、分からないものを入口の `catch (...)` で受けて Expected に変換する。
  - 根拠: `Ludellus-Native/native/src/world/proto/bytes.h:49` と `datagram.cpp:18,46` は runtime_error を投げる。
  - 担保: [gate — `bugprone-exception-escape` (入口が noexcept なので検出対象になる)、§C3.8 の fuzz_corpus で例外を失敗扱い。memory — REVIEW_VULNERABILITY]
  - 関係: RULE_CODE §9 の具体化
- **§C5.3 noexcept にする境界 — 必須**: 次の関数は必ず `noexcept` にし、内部の例外は最上位で catch してステータスとログに変換する。
  スレッドのエントリ / C API・JNI・Vulkan・FMOD・OS のコールバック / 実行時ロードしたライブラリからのコールバック (§C1.8) / `extern "C"`・JNI の export /
  外部由来入力デコードの公開入口 (§C5.2) / §C1.5 (1)(2) の境界で公開・実装する `I<Name>` の全メンバ関数 (DLL / so の向こう側で呼ばれる側。失敗は Expected で返す) /
  デストラクタ・ムーブ構築・ムーブ代入・swap。コメントに「Never throws」と書くだけで noexcept を付けないことは禁止。
  - `ERGO_HOT` (§C7.1) を兼ねる境界 (オーディオのデバイスコールバックなど) では、catch した例外をログに出さない。`std::atomic` のエラーフラグか
    ロックフリーのキューにエラーコードだけを積み、ERGO_HOT ではないスレッド (制御側の tick など) がそれを読んでログを出す。
    ERGO_HOT の関数本体では例外を投げうる呼び出しをしない (§C7.1 でヒープ確保を禁止しているので、残るのは third_party の呼び出しだけで、
    それは境界の `try` / `catch (...)` 1 か所で受ける)。
  - 根拠: `Ludellus-Native/native/src/world/net/quic/msquic_transport.cpp` は catch が 0 件。Ergo はスレッドを 5 箇所で起動する。`include/ergo/http/client.hpp` はコメントに「Never throws」と書くだけ。
  - 担保: [gate — clang-tidy `bugprone-exception-escape`・`performance-noexcept-move-constructor`・`performance-noexcept-destructor`・`performance-noexcept-swap`]
  - 関係: RULE_CODE §7 の具体化
- **§C5.4 [[nodiscard]] を付ける範囲 — 必須**: Expected やエラー enum を返す関数、リソースを確保してハンドルや所有権を返すファクトリ (`create_*` / `load_*` / `bind`) には
  `[[nodiscard]]` を必須とする。新しいハンドル型は整数の alias にせず、`[[nodiscard]]` 付きの struct で定義する。getter に一律で付けることは求めない (`modernize-use-nodiscard` は使わない)。
  - 根拠: `audio_engine.h` の `load_sound` と `bind.h` の `Handle bind` は、戻り値を捨てると unload / unbind できなくなる。
  - 担保: [gate — `-Wunused-result` (エラー化は §C4.3)、`bugprone-unused-return-value` (CheckedFunctions・CheckedReturnTypes)]
  - 関係: RULE_CODE §10 の具体化
- **§C5.5 外部 API の戻り値はすべて検査する — 必須**: `VkResult` / `HRESULT` を返す呼び出しは検査マクロ (`ERGO_VK_CHECK` 等) で受ける。
  - 根拠: `Ergo/src/render/stage_renderer.cpp:125-129` は vkMapMemory の結果を見ずに memcpy する。未検査の Vulkan 呼び出しが 29 件。
  - 担保: [gate — `bugprone-unused-return-value` の CheckedFunctions に `vkMapMemory` / `vkAllocate*` / `vkQueueSubmit` 等を、`vkCreate*` を正規表現 `^::vkCreate[A-Za-z0-9]*$` (LLVM 19 では各要素が正規表現) で登録し、CheckedReturnTypes に `^::VkResult$` を足す。関数ポインタ (volk / PFN_vk*) 経由の呼び出しと HRESULT は型で拾えないので、検査マクロで受ける]
  - 関係: RULE_CODE §7 の具体化
- **§C5.6 catch(...) を置ける場所 — 必須**: `catch (...)` は §C5.3 の境界 (§C5.2 の入口を含む) にだけ置く。空の catch は RULE_CODE §7 に従う。
  - 根拠: `Ludellus-Native/native/src/app/voice/winrt_voice_listener.cpp:154`。
  - 担保: [gate — `bugprone-empty-catch`]
  - 関係: RULE_CODE §7 を参照
- **§C5.7 Config と検証付きファクトリ — 必須**: 新規モジュールは既定値付きの `Config` を受け取る。メンバに値域や相互制約 (>0、min<=max、非空など) を持つ Config は `static Expected<T, Error> create(const Config&)` だけで
  構築できるようにし、検証の無いコンストラクタを公開しない。`initialize()` が false を返した後に黙って no-op になる二段階初期化は禁止。
  - 根拠: `Ergo/include/ergo/health/health.h` の `max_hp` はコメントに「> 0」とあるだけ。`audio_engine.h` は失敗後に「safe no-ops」になる。
  - 担保: [gate — 不正な Config で create が error を返すことを確かめる契約テスト]
  - 関係: RULE_CODE §9 の具体化
- **§C5.8 Release でも残す契約チェック — 必須**: 状態遷移の API (destroy / free) と信頼境界の前提 (外部由来の値に対する長さ・範囲・状態の前提) は、
  Release でも止まる §C5.9 の契約 (`LORICA_PRE` など、fail-fast。配布する構成の評価方式は §C5.9 (3)) で検査する。
  外部由来の入力そのものの拒否は契約ではなく §C5.1・§C5.2・§C2.3 のエラー経路で行い、契約は検証を通った値が満たすはずの前提に使う。`ERGO_HOT` の関数と、ERGO_HOT から呼ばれるアクセサは debug assert でよいが、それを通るテストを §C3.7 の sanitizer の下で回す。
  - 根拠: `Ergo/include/ergo/math/pool.h:151` は二重 destroy の検出を assert に頼っており、Release では UAF になる。
  - 担保: [gate — §C3.7。memory — 配布する構成の評価方式 (§C5.9 (3)) はレビュー]
  - 関係: RULE_CODE §9 の具体化
- **§C5.9 契約は Lorica の契約で書く — 必須** (2026-12-21 に契約の採用を決定、2026-12-24 に実装を Lorica と指示): 関数の値の契約
  (事前条件・事後条件・途中の条件) は、Lorica (`LUDIARS/Lorica`) の `Lorica::contracts` で書く。型で表せる契約は先に §C1 の concept で表し、
  Lorica の契約は値の契約に使う。AIFormat も各リポも、同じ役割のヘッダやマクロを別に持たない (§C8.2)。
  Lorica の契約は C++26 の契約 (P2900) の形を写したライブラリで、違反の種類・評価方式・違反オブジェクトの名前を標準に揃えている。
  言語の契約は clang と MSVC のどちらでもコンパイルできないので (§C4.11)、Lorica で書いておく。

  | 書くもの | Lorica | C++26 の形 | 書く場所 |
  |---------|--------|-----------|---------|
  | 事前条件 | `LORICA_PRE(cond)` | `pre(cond)` | 関数本体の先頭。他の文より前にまとめる |
  | 事後条件 (戻り値) | `return LORICA_POST_RETURN(expr, r, cond);` | `post(r: cond)` | `return` 文 |
  | 事後条件 (状態) | `LORICA_POST(cond)` | `post(cond)` | 条件に見せない局所変数より前 (スコープを正常に抜けるときに検査される) |
  | 途中の条件 | `LORICA_CONTRACT_ASSERT(cond)` | `contract_assert(cond)` | 本体の途中 |
  | 外から被せる契約 | `LORICA_CONTRACT(callable).pre(...).post(...)` | 対応する形は無い | `contracts/<対象>_cnt.hpp` ([FORMAT_CONTRACT.md](../FORMAT_CONTRACT.md)。`<lorica/contract_overlay.hpp>`) |

  - (1) **契約を前提に書き、DDD を守る** (2026-12-24 指示): ドメインの不変条件と関数の前提は、そのドメイン (§C8.7) の型と関数の契約として 1 箇所に書く。
    呼び出される側は契約が成り立つ前提で本体を書き、契約で表明した条件を本体や呼び出しの途中で検査し直さない
    (不要な null 検査・範囲検査でコードを汚さない。§C6.9)。
    契約に書くのは、正しいプログラムで常に成り立つ条件だけにする。外部由来の入力の拒否 (§C5.1・§C5.2・§C2.3) と設定不備の検出 (RULE_CODE §7.1) は
    契約にしない (評価方式が `ignore` なら消える。Lorica の SPEC-LR-CONTRACTS)。
  - (2) **条件に副作用を書かない**: 評価方式が `ignore` なら条件は評価されず、C++26 の契約では 0 回にも複数回にも評価されうる。
    `++` / `--` / 代入を書かず、状態を変える関数を呼ばない。条件は例外を投げない式にする (§C5.3)。
  - (3) **評価方式は build で決める**: `lorica_set_contract_semantic(<target> <ignore|observe|enforce|quick_enforce>)` で target ごとに決め、
    ソースには書かない (既定は `enforce`)。契約を含む inline 関数やテンプレートを共有する target には同じ評価方式を付ける
    (§C4.10。混ぜると、どの検査が動くかが決まらない)。**配布する構成 (release の preset) は `enforce` か `quick_enforce` にする**
    (§C5.8 の検査を配布物から外さない。2026-12-21 の決定を引き継ぐ)。`observe` と `ignore` は配布しない構成 (調査・計測) に限る。
    Release で契約を外したいという理由で `assert` やリポ独自のマクロに書き換えない。
  - (4) **ハンドラ**: 違反の報告先を変えるときは、ホストが起動直後 (スレッドを起こす前) に `lorica::contracts::set_violation_handler` を呼ぶ。
    製品のハンドラからは例外を投げない (違反を例外にして捕まえるのはテストのハンドラだけ)。ロガーを使うときは、そのロガー自身が契約を通らないようにする
    (ハンドラの実行中に同じスレッドで起きた違反は、ハンドラを呼び直さずに停止する)。ハンドラから戻ると `enforce` は停止する。
  - (5) **ランタイム**: `Lorica::contracts` は共有ライブラリのランタイムを 1 つ持つ。実行ファイルと、同じプロセスに入る全モジュールが同じランタイムをリンクし、
    配布物に含める (別々のランタイムや静的に埋め込んだコピーでは、ハンドラが共有されない)。取り込み方は `cpp/README.md`。
  - (6) **言語の契約への置き換え**: `contract_assert` と `<contracts>` は書かない (clang と MSVC でコンパイルできない)。想定コンパイラ (§C4.11) の両方が
    `__cpp_contracts` を持ったら、§C1.7 の表を「採用」に変える PR を出し、Lorica の `spec/feature/contracts.md` の Migration に従って置き換える
    (「既存コードへの適用方針」の一括移行と同じく、ロジックの変更を混ぜない)。
  - (7) **モバイル**: Apple のプラットフォーム (Apple clang) と Android (NDK) でも同じ `Lorica::contracts` で書く (2026-12-25 決定)。
    Lorica の堅牢化はこれらに対応していないので、`-DLORICA_BUILD_PROTECTION=OFF` で configure する。契約ランタイムは Lorica の堅牢化ではなく
    toolchain の既定でビルドされ、`lorica_harden_target` は使えない (Lorica の LR-CONTRACT-12)。
    Lorica が確かめているのは macOS での実行と Android 向けのビルドまでで、iOS 向けはビルドも確かめられていない (2026-12-25 時点。「未実装の担保」)。
  - 根拠: Ergo には Release でも残る契約チェックの共通マクロがまだ無く (`pool.h:151` は assert)、契約がコメントにしか書かれていない関数が多い (§C1.1 の根拠)。
    C++26 の契約を目標にすると決めたが (2026-12-21)、言語の契約は clang も MSVC も未対応。2026-12-24 のユーザ指示で、契約は Lorica の実装を使うと決めた。
    AIFormat に独自の契約ヘッダ (2026-12-21 の案の `ludiars/contract.h`) を置くと Lorica と役割が重なるので、置かない。
  - 担保: [hook + gate — 規則表の `contract_assert` / `<contracts>` (error) と、契約マクロの条件に入った `++` / `--` / 代入 (error)。
    gate — `lorica_set_contract_semantic` が未知の評価方式と、1 つの target への 2 つ目の評価方式を configure で止める (Lorica の LR-CONTRACT-11)。
    memory — (1) の契約に書く条件、(3) の配布する構成の評価方式、(4) のハンドラ (REVIEW_CODE_QUALITY)]
  - 関係: §C1 (型の契約) の補完。RULE_CODE §9 の具体化

## C6. 所有権・寿命・並行・永続化

- **§C6.1 所有は型で表す — 必須**: 新規・変更するコードでは、所有目的の生の `new` / `delete` と `malloc` / `free` を禁止し、`make_unique` / `make_shared` を使う。
  pimpl は `std::unique_ptr<Impl>` で持ち、デストラクタを .cpp で定義する。placement new とアロケータの内部だけは理由付きの NOLINT で許す。
  既存の手書き pimpl は、そのクラスを変更する PR で置き換える。
  - 根拠: `Ergo/src/blackboard/blackboard.cpp:50-51`、`bind/bind_engine.cpp:225,232`、`audio/audio_engine_fmod.cpp:44-45`、`world_time/world_time.cpp:114-115`。手本は `math/pool.h:39`。
  - 担保: [hook + gate — `modernize-make-unique`・`modernize-make-shared` (`owning-memory` は GSL 前提なので使わない)、規則表の `new Impl\b|\bdelete\s+impl_`]
  - 関係: RULE_CODE §10 の具体化
- **§C6.2 借用の表し方 — 必須**: 所有しない参照は、null にならないなら `T&`、null を取りうるなら `T*` にし、ヘッダのコメントに「借用であり、寿命は呼び出し側が持つ」と書く。
  呼び出し側のバッファに結果を書き込む関数は `std::span<T>` で受ける。
  - 根拠: 手本は `Ergo/include/ergo/render/frame_composer.h` の `RenderPassDesc::layers`。
  - 担保: [memory — 本文とレビュー]
  - 関係: RULE_CODE §10 の具体化
- **§C6.3 ハンドルと GPU 資源 — 必須**: OS のハンドル (HINTERNET、socket、FILE*、HMODULE) は取得した直後に `UniqueHandle<T, Deleter>` に入れる。
  RULE_CODE §10 の異常系の解放は、Vulkan の資源を複数作る構築関数では scope guard (成功したら dismiss) で実装する。
  フレームをまたいで GPU が参照しうる資源はデストラクタで即座に破棄せず、deletion queue か所有者を通して解放する。
  - 根拠: `Ergo/src/render/stage_renderer.cpp:119-122,213-215` は途中失敗でリークする。RAII の書き方が `src/ui/svg_raster.cpp:19` と `Ludellus-Native/native/src/http/winhttp_client.cpp:21` で別々に作られている。
  - 担保: [gate — 失敗を注入する CTest、Praesidium の `unix.Malloc`]
  - 関係: RULE_CODE §10 の具体化
- **§C6.4 C コールバックへの所有権の受け渡し — 必須**: C API に所有権を渡すときは、`release()` と受け取り側での unique_ptr への再取得を対にしたヘルパ 1 つに閉じ込める。
  ヘルパの外で `.release()` を呼ばない。
  - 根拠: `Ludellus-Native/native/src/world/net/quic/msquic_transport.cpp:22,81,122` は SendBuffer を 2 つの経路でそれぞれ delete している。
  - 担保: [hook + gate — cpp-tidy で `clang-analyzer-cplusplus.NewDelete` / `NewDeleteLeaks`、規則表がヘルパ外の `\.release\(\)` を検出。gate — Praesidium の解析パス (checker 集合に `cplusplus` を明示。「Revisor への提案」5)]
  - 関係: RULE_CODE §10 の具体化
- **§C6.5 ビュー型の寿命 — 必須**: `string_view` と `span` をメンバに持てるのは、名前が `*View` で終わる型だけ。
  - 非同期に実行されるラムダ (別スレッド、後で呼ばれるもの、キュー) に、ビュー・参照・イテレータをキャプチャしない。
  - `[this]` / `[&]` をキャプチャしたコールバックを、自オブジェクトの所有物でない登録先 (イベント源、スレッド、キュー、他オブジェクトのメンバ) に
    登録するときは、常に購読解除の RAII (`Subscription`) を受け取ってメンバに持つ。
  - ビューを返す関数には `ERGO_LIFETIMEBOUND` (`[[clang::lifetimebound]]` / `[[msvc::lifetimebound]]`) を付ける。
  - 根拠: 手本は `Ergo/include/ergo/blackboard/blackboard.h:43-49`。§C1.6 で span を導入するので対にする。
  - 担保: [hook + gate — 規則表の `std::(string_view|span<[^>]*>)\s+\w+_\s*[;{=]`。gate — clang の `-Wdangling-gsl` (エラー化は §C4.3)、`bugprone-dangling-handle`、`bugprone-return-const-ref-from-parameter`、§C3.7 の ASan (`detect_stack_use_after_return=1`)]
  - 関係: RULE_CODE §10・§11 の具体化
- **§C6.6 スレッド安全性の宣言 — 必須**: `std::thread` / `std::jthread` / mutex / `std::atomic` をメンバに持つクラスと、他スレッドで実行されるコールバックを登録するクラス (新規・変更するもの) は、ヘッダに
  `Thread-safety: thread-compatible|thread-safe|main-thread-only|<名前>-thread-only` と再入の可否を書く。複数スレッドから触る各メンバについて §C6.10 の共有方法を明記する。
  共有中に変えない物は非 atomic とし、公開と最後の使用の確認方法を書く。所有権を受け渡す物は、引き渡しと返却の同期を明記する。
  並行して更新する物は atomic 操作を使うか、注釈付きの `ergo::Mutex` (capability 属性付きラッパ) と `ERGO_GUARDED_BY` / `ERGO_REQUIRES` などで保護する。
  読み書きロックでは共有取得と排他取得を区別する。保護方法の記載がない共有メンバは禁止。
  - 根拠: `Ergo/src/log/log.cpp:41,49` (log.h は thread-safe と宣言) と `src/sound/audio_engine.cpp:153-154` はロックなしで書き換えるのでデータ競合。
  - 担保: [hook + gate — clang で `-Wthread-safety` (エラー化は §C4.3)、§C3.7 の tsan、LABELS `concurrency` (MSVC ではマクロを空にする)。規則表が `std::(thread|jthread|mutex|atomic)` のメンバを持つヘッダの変更に `Thread-safety:` 行が無い場合を検出。コールバックを登録するクラスはレビュー]
  - 関係: RULE_CODE §11 の具体化
- **§C6.7 グローバル状態とシングルトンを新しく作らない — 必須**: `static T& instance()`、それに委ねる名前空間スコープの便利関数、可変のグローバル状態、関数内の static 状態を
  新しく作らない。依存はコンテキストかコンストラクタで注入する。例外はログの出力先、Release で消えるデバッグツール、プラットフォームの入口 (JavaVM*) に限り、
  直前にコメントマーカー `// <REPO>_ALLOW_GLOBAL: <理由>` (Ergo なら `ERGO_ALLOW_GLOBAL`。マクロではない) を書く。
  - 根拠: `audio_engine.h:32`、`bind.h:33`、`log.cpp` の state()。テスト間で状態が漏れ、DLL ごとに別インスタンスになり、初期化順序も不定になる。手本は `frame_composer.h`。
  - 担保: [hook — マーカーの無い `static\s+[\w:<>]+\s*&\s*instance\s*\(` の追加を error で知らせる (止めない。§C9.5 (1))。gate — 同じ規則表で `cpp-build-policy` が fail]
  - 関係: RULE_CODE §16 の具体化
- **§C6.8 永続化の書き込みと読み込み — 必須**:
  - (1) セーブ・設定・成果物の書き込みは共通の `atomic_write_file(path, bytes) -> Expected` だけを使う (RULE_CODE §10 の回転方式のファイル版)。
    同じディレクトリの tmp に書き、flush と fsync (Windows は `FlushFileBuffers`) をしてから rename (Windows は `ReplaceFileW` か
    `MoveFileExW(MOVEFILE_REPLACE_EXISTING)`) で置き換える。rename の前に `remove_all` などで正本を消さない。
  - (2) 永続形式は magic か `version` を持つ。読む側は古い版を明示的な移行関数で受け入れ、新しすぎる版と壊れた版はエラーにする。
  - (3) 読めなかったファイルは `.broken` に退避し、既定値で上書き保存しない。
  - (4) ホットリロードは RULE_CODE §10 の回転方式に従い、書きかけのファイルを読まない ((1) で書かれたものだけを読む)。
  - 根拠: `Ludellus-Native/native/src/personal/artifact_store.cpp:49-50` は `fs::remove_all(dir)` → `fs::rename(partial, dir)` の間にクラッシュすると成果物が消える。`Ergo/src/scene/scene.cpp:140-145` は trunc で直書き、`:324` は version=1 を書くが読む側は検査しない。`Ergo/src/tela_graph/writer.cpp:146-160` と `player_link.cpp:68-85` は tmp+rename を別々に実装し fsync が無い。`player_link.cpp:44-45,90-95` は版不一致を `PlayerLink{}` に化けさせて次の保存で上書きする。`app/hot_file.h:30-40` は書きかけでも読む。手本は `riddle_progress_store.cpp:60-73` の `.broken` 退避。
  - 担保: [hook + gate — 版ごとの `tests/<module>/fixtures/v<N>/` を読む後方互換 CTest (`version` を上げる PR は新しい fixture を必須)、失敗注入 CTest (rename 失敗、途中で切れたファイル、新しすぎる版) で正本が残ることと `.broken` 退避を確認、規則表が io helper 外の `ofstream.*trunc` と rename 直前の `remove_all\(` を検出]
  - 関係: RULE_CODE §7.1・§10、RULE_TEST §2 (セーブ後方互換) を書く側から具体化
- **§C6.9 ナル安全 — 必須** (2026-12-24 指示): null を取りうるかどうかを型で表し、null を取りうる値を検査なしで使わない。
  - (1) null にならないものは、値・`T&`・`std::span`・`std::string_view` で受け渡す。null を取りうるものだけを `T*`・`std::optional<T>`・
    `Expected` (§C5.1) で表す (§C6.2)。
  - (2) null を取りうる値は、使う前に必ず分岐するか早期リターンで処理する (RULE_CODE §19)。検査していない `T*` の逆参照、
    `optional` の `*` / `value()`、`Expected` の値の取り出しを書かない。
  - (3) 外部 API・C API・実行時ロードから返る null は、受け取った場所で検査して (1) の型に直す (§C5.5)。null のまま内側へ運ばない。
  - (4) null でないことが設計で決まっている箇所は、(1) の型か関数の入口の契約 (§C5.9 の `LORICA_PRE`) で 1 回だけ表明する。
    表明した後の本体と、その先の呼び出しで同じ null 検査を繰り返さない (§C5.9 (1))。
  - 根拠: 2026-12-24 のユーザ指示。
  - 担保: [gate — `-Wnull-dereference` (§C4.3)、Praesidium の native 解析 (`clang --analyze` の null 逆参照の検査)。memory — (1) と (4) の型と検査の置き場所はレビュー]
  - 関係: §C6.2 と RULE_CODE §19 の具体化
- **§C6.10 メモリの運用を先に宣言する — 必須** (2026-12-31 指示): C++ のリポは、直下に `memory.architecture.json` を置き、外から指される物・使い回す物・
  生成か破棄に決まりがある物を、領域ごとに宣言する。書式は [FORMAT_MEMORY_ARCHITECTURE.md](../FORMAT_MEMORY_ARCHITECTURE.md)。
  - (1) **容量設計の第一の目標は予算に収めること。** 環境ごとの実効上限と各領域の取り分、同時に必要な量、満杯時の動作を決める。
    安全・アクセスは独立した必須条件とし、予算のために寿命、境界検査、同期、秘匿を損なわない。安全に収まらなければ、負荷を下げるか確保を断る。
  - (2) 配置、キャッシュと SIMD、共有とバリア、秘匿を明示する。共有は `immutable`・`mutable`・`atomic` に分け、公開と回収を両方書く。
    CPU と GPU の別々の確保は領域を分け、同じ確保は一度だけ数える。設計値、実測値、未計測を区別する。
  - (3) 寿命は `scope` → `unique` → `shared` → `batch` → `pool` の順に検討し、上で済むなら下を使わない。追跡の負担が無視できない物は `explicit` とし、作る関数と消す関数を対にする。
  - (4) フレームや非同期処理をまたぐ借用には番号を使い、使い回す番号には世代を付ける。失効を許す参照は確認から使用終了まで寿命を保つ。
    共有所有権自体を保持する場合と、寿命の保証された静的な物は書式 §10 の `free` に従う。生ポインタだけでは共有所有権を保てない。
  - (5) 領域を足す、予算・寿命・アクセス方法を変える PR では、同じ PR で宣言を直す。合っていない所は `gaps` に書く。
  - (6) 追跡の実装は各リポが持つ。共通のライブラリを前提にしない。
  - 根拠: ASan は大きな確保の中での論理的な解放を自動では把握しない。コンテナの注釈や手動の poison により、アクセス禁止中の使用を検出できる場合がある。
    再びアクセスを許した同じアドレスでは、古い番号と新しい番号を ASan では識別できない。世代と借用期間も検査する。
    [Clang のコンテナ検査](https://clang.llvm.org/docs/AddressSanitizer.html)・[独自アロケータの注釈](https://github.com/google/sanitizers/wiki/AddressSanitizerManualPoisoning)。
  - 担保: [memory — 宣言と実装の一致はレビュー。形の検査は `schemas/memory-architecture.schema.json` で行えるが、各リポの gate は「未実装の担保」]
  - 関係: §C6.1〜§C6.6 の前提
- **§C6.11 変えない・狭くする・移す — 必須** (2026-12-31 指示): RULE_CODE §19 の const 既定を、C++ では次のように書く。**新しく書く行と変える行だけ**に適用し、既存の行を直すためだけの PR を求めない。
  - (1) ローカル変数は `const` を既定とし、変えるものだけ外す。持ち主が外へ貸すときは `const T&` を既定とし、書き換えさせる口は別の関数に分ける。
  - (2) 変数は、使う直前に、使う範囲の中で宣言する。
  - (3) ムーブ元になる変数には必要に応じて `const` を付けない。名前のある変数を消費する関数に渡すときは `std::move` を使う。
    これは値の分類を変える操作であり、実際に移動するかは呼び出す関数による。同型のローカル変数を値で返す場合は、コピー省略を妨げないよう `return value;` とする。
    移動後の変数を再代入まで使わないのは本規約の制限である。
  - (4) 大きい物と、資源を持つ物の写しは、呼び出し側に見えるようにする (コピーを `delete` し、`clone()` を用意する)。
  - 根拠: 2026-12-31 のユーザ指示。C++ の `const` は、書かなければ付かず、ポインタの先は守らない。
  - 担保: [gate — `bugprone-use-after-move` (§C9.3)。検出は一部であり、実際の移動や全経路での安全を保証しない。memory — 各項をレビュー。`const` の付け忘れの検査は「未実装の担保」]
  - 関係: RULE_CODE §19 の具体化

## C7. リアルタイム処理と決定性

- **§C7.1 ホットパスの禁止事項 — 必須**: `ERGO_HOT` (共通マクロ) を付けた関数では、ヒープ確保 (コンテナの構築・resize、std::function の代入を含む)、mutex の取得、
  ファイル I/O、ログを禁止し、関数を `noexcept` にする。
  - オーディオデバイスのコールバックとミキサ、新しく作るレンダーレイヤーの `record` には `ERGO_HOT` を必須とする。
  - 作業バッファは初期化時に確保する。スレッド間の受け渡しはロックフリーのリングバッファかダブルバッファで行う。
  - render スレッドのそれ以外の部分は RULE_TEST §2 の frame budget に任せる。
  - 根拠: `Ergo/src/sound/audio_engine.cpp:197-204` の mixVoices は毎周期 mutex を取り、vector を確保し、ロックを持ったまま `audio_decoder.cpp:148` のファイル read を呼ぶ。
  - (推奨) clang 20 以降のホストでは `[[clang::nonblocking]]` と `-Wfunction-effects` を併用する (ゲート外)。
  - 担保: [gate — global `operator new` を差し替えて確保回数を数える CTest (ウォームアップ 10 回の後、100 回実行して確保の増分が 0)]
  - 関係: RULE_CODE §11 への追加
- **§C7.2 ロジック層の乱数 — 必須**: ロジック層では共通の決定的な RNG (固定アルゴリズムと整数の範囲写像を持つ。Ludellus-Native の `GenRng` を ergo_common に昇格させる) を使い、seed は外から注入する。
  - ロジック層では `std::*_distribution` と `std::random_device` を禁止する。ロジック層以外では標準の分布を使ってよいが、seed は注入できるようにする。
  - `this` のアドレスや時刻から seed を作ることは全層で禁止。`random_device` は暗号用途・nonce と、「0 = 自動」と明記した Config の場合だけ使える。
  - 根拠: 分布クラスの実装は MSVC / libc++ / libstdc++ で異なるので、Ludellus-Native の world 層の 31 箇所で盤面がプラットフォームごとに変わる (`game_variation.cpp:8`)。`Ergo/src/particle/particle_system.cpp:14` は this のアドレスを seed にしている。
  - 担保: [hook + gate — ロジック層に限った規則表の `_distribution<|random_device`、§C3.11 のゴールデン照合。`cert-msc32-c` / `cert-msc51-cpp` は固定 seed を違反と判定するので使わない]
  - 関係: RULE_CODE §16 の具体化
- **§C7.3 ロジック層の時刻 — 必須**: RULE_CODE §16 の時刻の注入を、ロジック層では `*_clock::now()` の直接呼び出し禁止として具体化する
  (dt 引数か時計の interface で受ける)。
  - 根拠: `Ludellus-Native/native/src/app/online_runtime.cpp:30`。
  - 担保: [hook + gate — ロジック層に限った規則表の `_clock::now\(` (対象を絞るので profile や log の誤検知は出ない)]
  - 関係: RULE_CODE §16 の具体化
- **§C7.4 浮動小数の決定性 — 必須**:
  - (1) `ludiars_cxx_usage` (§C4.2) で clang / gcc に `-ffp-contract=off`、MSVC に `/fp:precise` を付ける (`/fp:contract` は付けない)。inline ヘッダの演算を consumer の TU でも揃えるため PUBLIC で伝播させる。
    ロジック層の target では `-ffast-math`・`-Ofast`・`/fp:fast` を禁止する。
  - (2) ロジック層では `std::sin/cos/tan/atan2/pow/exp/log` などの libm 超越関数を直接呼ばず、ergo_common の決定的な実装 (多項式近似の自前実装。§C3.11 のゴールデンで固定) を通す。
  - (3) SIMD の高速経路は、公開ヘッダで「bit 一致」か「近似」のどちらかを宣言する。bit 一致と宣言したものは scalar と同じ評価順序で実装し、水平加算でリダクションの順序を変えない。
  - (4) 乱数から整数の範囲への写像を浮動小数経由で行わない。整数の API で行う。
  - 根拠: `Ergo/include/ergo/math/batch.h:14` は「SSE2 の結果は scalar と bit 一致」と宣言するが、:110-133 の dot_f32 は 4 レーンで累積してから水平加算するので順序が違う。Ergo と Ludellus-Native の CMake には `ffp-contract`・`/fp:`・`ffast-math` の指定が 0 件で、arm64 clang の既定 (fp-contract=on) では :100 の `a[i] += s * b[i]` が fmadd に縮約され x64 と結果が分かれる。`Ludellus-Native/native/src/world/scene/enemy_remap.cpp` は world 層で std::sin 等を 6 回呼ぶ。`src/suika/game.h:33-38` の next_f は 1.0 を返しうるので next_int(max) が max を返す off-by-one がある。
  - 担保: [hook + gate — configure でロジック層 target のフラグに fast-math 系があれば FATAL、規則表がロジック層の `std::(sin|cos|tan|atan2|pow|exp|log)\(` を検出、§C3.11 の SIMD / scalar `memcmp` と bit 一致のゴールデン照合]
  - 関係: RULE_CODE §16 を浮動小数へ具体化

## C8. API の形・命名・依存の衛生

- **§C8.1 命名 — 必須**: 新しく追加する識別子とファイルは次に従う。既存の公開名とファイル名は、モジュール単位で移行する Issue なしには改名しない。
  - 名前空間は `<repo>::<module>`。target `<repo>_<module>` と `include/<repo>/<module>/` に一致させる。
  - 型・concept・enum の値は PascalCase、関数と変数は snake_case、private メンバは末尾 `_`、interface は前に `I`。
  - constexpr 定数は `k` + PascalCase に一本化する (UPPER_SNAKE は使わない)。マクロは §C8.2。
  - ヘッダは `.h` と `#pragma once`。get / set の接頭辞は禁止しない (既存の `set_*` が 57 件)。
  - 根拠: `Ergo/include/ergo/sound/` は camelCase (`setVolume`)、`audio/` は snake_case で混在。定数は k が 15 件、UPPER が 8 件。`.hpp` が 1 件。
  - 担保: [gate — `readability-identifier-naming` を clang-tidy-diff で変更行に適用。memory — interface の `I` 接頭辞はレビュー (機械検査しない)]
  - 関係: RULE_CODE §4 の具体化
- **§C8.2 名前空間とマクロの衛生 — 必須**: ヘッダではどのスコープでも `using namespace` を禁止する。ヘッダ内の実装詳細は `::detail` に置く。
  新しいマクロは `<REPO>_<MODULE>_UPPER_SNAKE` を必須とする。例外は common モジュールが定義し、下の **共通マクロ表** に列挙したものだけで、`<REPO>_` 直下を許す。
  契約のマクロは Lorica のもの (§C5.9 の `LORICA_PRE` など) を使い、同じ役割のマクロを各リポで作らない
  (Release でも残る契約チェックに `ERGO_EXPECTS` のようなリポ独自のマクロを作らない)。
  既存の `BIND_VAR` / `BIND_FN` は互換 alias を付けて Issue で移行する。
  - 根拠: `Ergo/include/ergo/bind/bind.h` のマクロはホストのマクロと衝突しうる。共通マクロにまで MODULE を要求すると、本規約自身が導入するマクロが gate で落ちる。
  - 担保: [hook + gate — `google-global-names-in-headers`、`cppcoreguidelines-macro-usage` (AllowedRegexp は `^<REPO>_<MODULE>_` と共通マクロ表から生成)、規則表のヘッダ内 `using namespace`]
  - 関係: RULE_CODE §3 の具体化

  | 共通マクロ (Ergo) | 用途 | 規約 |
  |------------------|------|------|
  | `ERGO_HOT` | ホットパスの宣言 | §C7.1 |
  | `ERGO_GUARDED_BY` / `ERGO_REQUIRES` | スレッド安全性注釈 | §C6.6 |
  | `ERGO_CAPABILITY` / `ERGO_ACQUIRE` / `ERGO_RELEASE` | 注釈付き `ergo::Mutex` の実装に必要な capability 注釈 | §C6.6 |
  | `ERGO_VK_CHECK` | VkResult の検査 | §C5.5 |
  | `ERGO_LIFETIMEBOUND` | ビューを返す関数の寿命注釈 | §C6.5 |
  | `ERGO_LOG_*` | 共有ロガー | §C8.4 |
- **§C8.3 Config / Desc 構造体 — 必須**: 新規・変更する `*Config` / `*Desc` / `*Info` は、コンストラクタと private メンバを持たない集約にし、全メンバに既定値を書く (検証は §C5.7)。
  指示付き初期化子で構築し、2 要素以上を位置だけで集約初期化することは禁止。
  - 根拠: Ergo の公開 API は Config とクラスの組を基本にしている (`score.h:18`、`input/types.h:97`)。`custos_module.h:18` はすでに `{ .port = 5198 }` を推奨。メンバを追加すると位置で初期化した値が黙ってずれる。
  - 担保: [hook + gate — 規則表の `(Config|Desc|Info)\s*\{\s*[^.}\s]`。gate — clang の `-Wreorder-init-list` (エラー化は §C4.3。MSVC は C7560 が常にエラー)]
  - 関係: RULE_CODE §6 の具体化
- **§C8.4 ログ — 必須**: リポごとに共有ロガーを 1 つ指定する。Ergo とそれを取り込むリポは `ERGO_LOG_*`、Pictor のような下位のリポは自前の 1 つを持つ。
  - ライブラリのコードで `std::cout` / `std::cerr`、`printf`、`fprintf(stderr|stdout)` を直接書かない。CLI・demo・tools・tests の main と、ロガーの実装 1 ファイルは例外。
  - ロガーは Android では logcat に出力する。printf 形式のエントリには format 属性を付ける (MSVC の C4774 は §C2.1)。`ERGO_HOT` の関数からはログを呼ばない。
  - 根拠: `Ergo/src/render/stage_renderer.cpp:79,223`、`src/particle/renderer.cpp:191`、`Ludellus-Native/native/src/identity/cernere_ws_adapter.cpp:47-155`。Android では stderr の出力が消える。`log.h:44` に format 属性が無い。
  - 担保: [hook + gate — 規則表がロガー経路を宣言したリポに限って直接出力を検出、`-Wformat=2`]
  - 関係: RULE_CODE §15 の「Vestigium 経由」を、C++ では共有ロガー (`ERGO_LOG_*`) 経由に読み替える。Vestigium への転送が必要な場合は、ロガーの実装 1 ファイルに閉じる
- **§C8.5 公開ヘッダを最小にする — 必須**: 公開ヘッダで Vulkan・FMOD・curl・windows などの third_party / OS ヘッダを新たに直接 include しない。
  `vk_fwd.h` のような前方宣言ヘッダか pimpl で隠す。Vulkan を公開 API とするリポ (Pictor) は許可リストに載せる。
  - 根拠: 手本は `Ergo/include/ergo/render/vk_fwd.h` と `audio_engine.h`。`particle/renderer.h:15` は Vulkan を直接 include している。
  - 担保: [hook + gate — 規則表が `include/` 追加行の SDK ヘッダ (`vulkan` / `vk_mem_alloc` / `volk` / `fmod` / `curl` / `windows` / `winsock2` / `d3d12` / `dxgi` / `jni` など。正確なパターンは規則表を正とする) の include を、`cpp-rules.json` の `publicIncludeAllow` を除いて検出。gate — §C3.6 の header set]
  - 関係: RULE_TEST §2 (consumer のリンク) の前提
- **§C8.6 定数 — 必須**: 数学定数は `std::numbers`、ビット演算は `<bit>` を使う。`#define M_PI` のようなマクロ定数は禁止。
  - 根拠: `Ergo/src/physics2d/body.cpp:5-6`。
  - 担保: [gate — `modernize-use-std-numbers`]
  - 関係: RULE_CODE §6 の具体化
- **§C8.7 Anatomia を使い、ドメインをコメントに書く — 必須** (2026-12-24 指示): C++ のコードも Anatomia でドメインを管理する (RULE_CODE I-0)。
  - (1) 新しいファイルを書く前に `anatomia where` で着地するドメインを確かめ、`spec/domains/<name>.domain.json` の `membership` に入れる。
    提出前に `anatomia verify` を通す (手順は RULE_CODE I-0 と HARNESS §2.0 を正とする)。
  - (2) C++ のソースとヘッダは、ファイル先頭のコメントに、属するドメインを `Domain: <name>` の 1 行で書く (`<name>` は `spec/domains/<name>.domain.json` の `name`)。
    新しいファイルには必ず書き、既存のファイルは変更する PR で足す。1 ファイルは 1 つのドメインに属する (2 つ書きたくなったら分割する。RULE_CODE §2)。
  - (3) コメントのドメインと `membership` が食い違うときは `membership` を正とし、コメントを直す。
  - 根拠: 2026-12-24 のユーザ指示。ドメインはパスの対応表 (`membership`) にあり、ファイルを開いただけでは人にも AI にも見えない。
  - 担保: [gate — Anatomia の membership とレイヤ検証 (`anatomia verify` と Revisor の Anatomia gate。RULE_CODE I-0)。
    memory — `Domain:` の行はレビュー (規則表の検査は未実装。「未実装の担保」)]
  - 関係: RULE_CODE I-0 の C++ 具体化
- **§C8.8 ゴッドクラスを作らず、3,000 行以上のファイルを置かない — 必須** (2026-12-24 指示、上限の行数は 2026-12-25 に決定): クラスと翻訳単位は
  単一の責任で切る (RULE_CODE §1・§2)。分割の判断軸は責任で、行数は見直しのきっかけにすぎない。そのうえで RULE_CODE §2 の行数を C++ にも適用する。
  **3,000 行以上の C/C++ のソース・ヘッダはあってはならない。** 1,000 行を超えたら、単一責任である理由を説明できるかを点検する。
  - 上限は「ここまでは書いてよい」という目安ではない。上限より小さいファイルも RULE_CODE §1・§2 で分割を判断する。
  - 上限に達したファイルは、行数で機械的に切らず、責任の単位 (§C8.7 のドメイン、§C8.9 のモジュール) で分割する。
  - 生成物や大きな定数表も例外にしない (分割するか、ソースの外のデータにする)。`third_party/` は対象外 (§C4.8)。
  - 根拠: 2026-12-24 のユーザ指示 (当初は 1 万行)。2026-12-25 に、全言語の絶対上限を 3,000 行、見直しの目安を 1,000 行と決めた (RULE_CODE §2)。
  - 担保: [hook + gate — 規則表の `file-length` (変更したファイルが 3,000 行以上なら error。抑制も無効化もできない)。
    memory — 1,000 行の点検とゴッドクラスの判定はレビュー (REVIEW_CODE_QUALITY・REVIEW_DESIGN)]
  - 関係: RULE_CODE §1・§2 の具体化
- **§C8.9 ANA に従い、モジュール間の依存を避ける — 必須** (2026-12-24 指示): モジュールは Agent-Native Architecture (ANA) に従って切る。
  モジュール同士を直接依存させず、公開契約 (公開ヘッダと §C1.4 の concept) を介して組み合わせる。作業に要るモジュールだけを組み合わせて
  局所的にビルド・起動でき、別の組み合わせで再利用できるようにする。
  - (1) モジュールは公開契約ごとにビルドを分ける (ANA の原則「モジュール分割」)。1 つのモジュールを変えたときに再ビルドされる対象を、
    そのモジュールと、その公開契約を使う側に限る。
  - (2) 同じ層のモジュール (Ergo なら `ergo_<domain>` 同士) を互いに include / リンクしない。共有するものは下層の共通モジュールに置き (§C1.4)、
    組み合わせは上位 (アプリ・ツール・テスト) が行う。既存の依存は是正 Issue で扱い、新しく足さない。
  - (3) 使わないモジュールを外した構成でビルド・起動できるようにする (ANA の原則「実行環境の分離」。GPU・音声・外部 SDK の分離は §C3.10)。
  - 詳しくは ANA の正本 <https://agent-native-architecture.nyangame.chatgpt.site/> を参照する。
  - 根拠: 2026-12-24 のユーザ指示。Ergo の CLAUDE.md は `ergo_<domain>` 同士の cross-import を禁止している (§C1.4 の根拠)。
  - 担保: [gate — Anatomia の membership とレイヤ検証、§C3.9 の consumer のリンクテスト、§C4.7 (他リポの `src/` を include しない)。
    memory — モジュールの切り方と組み合わせはレビュー (REVIEW_DESIGN)。CMake の依存グラフによる検査は置いていない (「採らなかった論点」)]
  - 関係: RULE_CODE §3 の具体化。§C1.4・§C3.10・§C4.5・§C4.7 の補完

## C9. 機械担保と運用

- **§C9.1 正本の書式 — 必須**: 本書の各 §C は「規約文」「根拠」「担保 (memory / hook / gate と手段)」「関係 (具体化元の RULE_CODE §N。無ければ新規)」を持つ。
  REVIEW の対応先は「担保マトリクス」の REVIEW 列で 1 つ以上示し、対応先の REVIEW にはその規約を確かめる C++ 項目を置く。
  RULE_CODE の「運用」の「言語別 RULE」の行から本書を指す。
  - 根拠: HARNESS.md「ハーネスの原則」。
  - 担保: [gate (未実装。「未実装の担保」) — `AIFormat/scripts/check-rule-ids.mjs` で、ID の重複、参照する §N の実在、REVIEW との対応、規則表の各規則が実在する §C を指すことを検査する。実装されるまでは memory]
  - 関係: RULE_CODE「運用」の拡張
- **§C9.2 スキルと委託 — 必須**: Castra の `cpp-conventions` スキル (`Castra/.claude/skills/cpp-conventions/SKILL.md`) は本書への参照リンクにする
  (本文は写さず、使うたびに正本の本書を読ませる。スキルに置くのは読む順序・機械で止まるもの・フックが見る範囲・ローカルで回すコマンド・委託 template の場所と、
  着手前に §C 違反を指摘するなどの挙動の指示だけ)。
  coding-conventions には「C/C++ は cpp-conventions」の 1 行だけを足す。
  リポの CLAUDE.md には正本へのリンクと固有の指示だけを書く。C++ の委託用 delegation template (`Castra/.claude/delegation-templates/`) には、本書のパス、§C3.4 の gate のコマンド
  (`cpp-format` と `cpp-tidy` は §C9.3 のコマンド、`cpp-build-policy` は規則表の CLI、`ctest` は `verify`、`ctest-asan-ubsan`)、
  仕上げる前に Praesidium の CLI をローカルで回し、落ちた検査を警告パス・展開パス・解析パスで再現する手順 (フラグは RV-PRAESIDIUM-03 を参照) を固定文で入れる。
  Codex にはフックが効かないので、hook で担保する規則は必ず §C9.5 の規則表を通して `cpp-build-policy` gate にも載せ、hook だけの規則を作らない (例外は §C9.5 (a) の要点表示だけ)。
  `cpp-conventions` スキルは C/C++ のソースとヘッダ (Revisor `src/praesidium/languages.mjs` の拡張子表: `*.c` / `*.cc` / `*.cpp` / `*.h` / `*.hpp` など) と
  `CMakeLists.txt` / `*.cmake` / `CMakePresets.json` / `shaders/*` を編集するときに読み込まれるよう、description にこれらの拡張子とパスを書く。
  - 根拠: HARNESS §2.0、`Castra/.claude/delegation-templates/`。
  - 担保: [memory — Castra の `cpp-conventions` スキル、coding-conventions の 1 行、C++ の委託 template (いずれも Castra の C++ harness の PR で実装)。
    参照切れを見つける §C9.1 の検査は未実装]
  - 関係: RULE_CODE「運用」の具体化
- **§C9.3 ツール設定の正本と版の固定 — 必須**: `.clang-format` / `.clang-tidy` / `.editorconfig` は [`cpp/`](./) からコピーし、先頭に正本の版を書く。
  - リポ側で上書きできるのは末尾のキーと CheckOptions の追記だけ。third_party には `DisableFormat: true` を置く。
  - clang-format と clang-tidy は **LLVM 19 に固定** する。正本の check と option は、LLVM 19 の `clang-tidy --verify-config` が
    `No config errors detected.` だけを出すものに限る。LLVM 20 で入る名前と option は、版を上げる PR で入れる。
  - 整形の検査は `git clang-format --diff -q --extensions <C/C++ の拡張子> <merge-base>` で行い、終了コードではなく出力の有無で判定する。
    - `-q` が無いと、整形済みでも「clang-format did not modify any files」などの 1 行が出て、出力が空にならない。
    - `--extensions` には規則表と同じ C/C++ の拡張子 (Revisor `languages.mjs` の表から `.inc` / `.def` の断片を除いたもの) を渡す:
      `c,cc,cpp,cxx,c++,cppm,ixx,mpp,ccm,cxxm,c++m,m,mm,h,hh,hpp,hxx,h++,inl,ipp,tpp,tcc` (大文字小文字を区別しないので `.C` / `.M` も入る)。
      git clang-format の既定の一覧 (LLVM 19) には `json`・`js`・`ts`・`java`・`proto`・`cs`・Verilog も入っており、正本の `.clang-format` は `Language:` を
      持たず全言語に効くので、指定しないと §C2.10 の `praesidium.json` の登録まで整形の差分になって落ちる。
      シェーダは既定の一覧に無く、clang-format に GLSL の読み方も無い (C++ として読む) ので対象にしない。
  - clang-tidy は clang-tidy-diff で変更行に限定する:
    `git diff -U0 --no-color --no-ext-diff --src-prefix=a/ --dst-prefix=b/ <merge-base> | clang-tidy-diff -p1 -path <verify preset のビルドディレクトリ> -quiet -iregex '.*\.(c|cc|cpp|cxx|c\+\+|cppm|ixx|mpp|ccm|cxxm|c\+\+m|m|mm|h|hh|hpp|hxx|h\+\+|inl|ipp|tpp|tcc)'`。
    LLVM 19 の clang-tidy-diff と clang-tidy で、リポの `.clang-tidy` と verify preset の `compile_commands.json` (§C4.4) を使う。
    finding は `.clang-tidy` の `WarningsAsErrors` でエラーになるので、終了コードで判定する。
    - `-iregex` には整形と同じ C/C++ の拡張子を渡す (大文字小文字を区別しない)。clang-tidy-diff の既定 (`.*\.(cpp|cc|c\+\+|cxx|c|cl|h|hpp|m|mm|inc)`) は
      `.hh`・`.hxx`・`.h++`・`.inl`・`.ipp`・`.tpp`・`.tcc` とモジュール単位の綴りを外すので、それらの変更は「No relevant changes found.」で exit 0 になる。
      既定にある `.cl` (OpenCL) と `.inc` の断片も外す。断片は単独でコンパイルできるとは限らず (Revisor も main file にしない)、X マクロの表などは
      変えると clang のエラーで落ちる。
    - `git diff` のオプションは、利用者の git 設定 (`diff.noprefix`・`color.diff=always`・`diff.external`) で diff の形が変わり、clang-tidy-diff が
      変更を 1 つも拾わずに exit 0 になるのを防ぐ。
  - どちらも未追跡のファイルを見ないので、ローカルで回すときは新しいファイルを先に `git add -N` (か commit) する。
  - 有効にする check は正本に名前で列挙する (`clang-analyzer-optin.taint.*` と `clang-analyzer-cplusplus.*` を含む)。グループのワイルドカードは、除外する check の一覧を付けた場合だけ許す。
  - 根拠: Ergo と Ludellus-Native にはこれらの設定ファイルが無い。`modernize-use-constraints` (17 以上)、`bugprone-return-const-ref-from-parameter` と optin.taint の TaintedAlloc (19 以上) を使うため。
  - 担保: [gate — `cpp-format`、`cpp-tidy`]
  - 関係: 新規
- **§C9.4 抑制の作法 — 必須**: 抑制は `// NOLINT(<check>): <理由> (§Cn)` と同じ形式の `NOLINTNEXTLINE` / `NOLINTBEGIN` に限り、`NOLINTEND` は
  `(<check>)` だけを書く。チェック名や理由の無い NOLINT は禁止。規則表の finding を抑制するときの check 名は `cpp-rules-<§C 番号>` (例: `cpp-rules-C2.5`)。
  コンパイラ警告の抑制は MSVC の `#pragma warning(disable: <番号>)` だけを許す。`#if defined(_MSC_VER)` の中に置き、直前の行に同じ形式で理由を書き、
  `#pragma warning(push)` / `(pop)` で範囲を閉じる。
  - それ以外の抑制は、理由や push / pop の有無にかかわらず禁止する: `#pragma clang|GCC diagnostic ignored|warning`、`_Pragma` と `__pragma`
    (MSVC の `__pragma(warning(...))` も含む)、`#pragma system_header` (`clang` / `GCC` 付きを含む)、`[[clang::suppress]]` / `__attribute__((suppress))`、
    `__clang_analyzer__` の参照など。規則表は clang / GCC の diagnostic pragma・`_Pragma`・`system_header`・`suppress` 属性・`__clang_analyzer__` を
    抑制できない error (`suppressible: false`) として報告する。Praesidium の `native.analysis-suppression` は、上の全部に加えて規則表が見ない形
    (GNU の linemarker、`suppress` と `gsl` の `#define` / `#undef`、`analyzer_noreturn`、`__INCLUDE_LEVEL__` / `__BASE_FILE__` など) を含む一覧をリポ全体で拒否する
    (規則表はその一部だけを変更行で見る。一覧は RV-PRAESIDIUM-01 を正とする)。
    `#line` 指令は生成したパーサが使うので拒否されないが、ユニットが読むリポのファイルにあると、そのユニットの host package の analyzer report は
    advisory にならず `host-report-relocatable` で fail になる (§C2.11、RV-PRAESIDIUM-03)。そうして落ちたときは、生成物を `#line` を出さない設定で生成し直す (fail を抑制で消さない)。
  - Praesidium の禁止 API と analyzer の警告は抑制せずにコードを直す。
  - 根拠: Praesidium は抑制を持たない設計 (RV-PRAESIDIUM-01)。ソース内の pragma は PR が `-w` を渡すのと同じ効果を持つので、2026-11-08 に Praesidium は
    理由の有無にかかわらず拒否すると決め、本規約の許可を MSVC の `#pragma warning` に狭めた (規約どおりの 1 行がそのリポの全 PR を止めていた)。
    Ergo の NOLINT は 0 件なので、今のうちに作法を決められる。
  - 担保: [hook + gate — 規則表 (`check-cpp-suppressions` を統合) が変更行を検査。Praesidium の字句規則 (§C9.5 (b) の hook と Revisor の preflight)]
  - 関係: RULE_CODE §7 の具体化
- **§C9.5 規則表と PostToolUse フック — 必須**: 正規表現による検査は `cpp/rules/cpp-rules.mjs` 1 つにまとめる。各規則は §C 番号・対象パス・重大度 (warn / error) を持ち、2 つの経路が同じ表を使う。
  止めるのは gate (warn も error も fail にする) と Praesidium の preflight で、hook は操作を止めない ((1))。
  - (1) hook: C++ / CMake / シェーダを Edit / Write したとき `Castra/.claude/hooks/cpp-convention-check.mjs` が動く。3 秒以内に終わり、操作は止めない
    (exit は常に 0。所見は PostToolUse の追加コンテキストで返し、error の所見も gate で fail するのでその場で直させる)。
    (a) セッションとリポの組ごとに最初の 1 回だけ要点を表示する / (b) 編集したファイル 1 本に `Revisor/src/praesidium/rules.mjs` の `sourceFindings` を適用する
    (rules.mjs が読むのは同じディレクトリの `languages.mjs`・`native-lexer.mjs`・`javascript-evaluation.mjs` だけ) / (c) 規則表のうち単一ファイルの規則
    (scope が added-lines / new-file / file。new-file の規則は新しいファイルだけ、file の規則は足された行があればファイル全体を見る) を、HEAD から作業ツリーまでに足された行 (未追跡のファイルは全体) に適用する。変更集合の規則 (§C2.12・§C3.5・§C3.8) と、
    ブランチで先にコミットした行は hook では見ず、(2) の gate (merge-base) に任せる。git が失敗・時間切れのときと、workspace (Castra の `.claude` を持つディレクトリ) の外の
    リポ (そのリポの git 設定のコマンドを走らせないよう git を使わない) では、ファイル全体に適用し、既存の行の所見が混じりうると注記する。
    Revisor・AIFormat の clone はあるのに検査器を読み込めないとき (古い clone など) は、セッションごとに 1 回「Praesidium tripwire 未実行」
    「AIFormat の規則表 未実行」と出す。clone が無い環境では何も出さずにその検査器を外すので、そこでは Praesidium の preflight (gate) と
    `cpp-conventions` スキルのローカル実行の手順が担保する。
  - (2) gate: `cpp-build-policy` が merge-base の diff に規則表を適用し、warn 以上を fail にする。
  - 規則表は C/C++ を Praesidium と同じ字句処理 (Revisor `native-lexer.mjs` の同期コピー) で読む。C と C++ のどちらにもなるファイル (ヘッダ・`.C`・`.M`) では、
    C にも当てはまる規則 (§C1.8・§C2.1・§C9.4) を C17・C23・C++ の全部の読み方で照合し、それ以外の C++ の規則は C++ の読み方だけで照合する。
    このため C++ ヘッダの raw 文字列の中に書いた禁止 API の呼び出しや抑制 pragma も、C の読み方ではコードなので報告される (Praesidium の字句規則と同じ)。
    ヘッダの raw 文字列に入れるソース片 (シェーダなど) には禁止 API と抑制 pragma を書かないか、raw 文字列を .cpp に置く。
    C の読み方では raw 文字列の中の `// NOLINT` も注釈として §C9.4 の形式の検査を受け、桁区切り (`1'000`) や raw 文字列の閉じの後ろに書いた NOLINT は
    見えない。ヘッダの NOLINT は桁区切りと raw 文字列の無い行に書く。
    小文字の `.m` は、Praesidium と同じく C 系の印 (指令・`{`・`@import` など) が無ければ MATLAB などのファイルとして読まない。
  - clang-tidy はフックに入れない (3 秒に収まらないため)。
  - リポ単位の規則の無効化は、`cpp-rules.json` の `disable` に §C 番号か規則名と理由を書く。`suppressible: false` の規則 (§C1.7、§C1.8 の `load-library`、
    §C2.1、§C2.2、§C6.7、§C9.4) と、それを含む §C 番号は無効にできず、書くと規則表が例外で止まる (§C9.4)。
  - 根拠: 既存の `code-convention-check.mjs` は .cpp / .h を対象にしているが行数しか見ない。Codex への委託では hook が効かない (§C9.2)。
  - 担保: [hook — Castra の `.claude/hooks/cpp-convention-check.mjs` (Castra の C++ harness の PR で実装)。gate — `cpp-build-policy`]
  - 関係: RULE_CODE「運用」の harness 層
- **§C9.6 変更範囲の原則 — 必須**: format / tidy / build-policy の gate は merge-base からの変更集合だけに適用する。変更集合とは、変更行、変更 TU、
  変更ヘッダを include している TU (`clang -MM` で展開) を指す。merge-base が取れないときは全域検査に切り替えず、理由を出して fail にする。適用の詳細は「既存コードへの適用方針」。
  - Praesidium で変更範囲に限られるのは native 解析 (RV-PRAESIDIUM-03) だけで、字句規則 (RV-PRAESIDIUM-01) は PR ごとにリポ全体の追跡ファイルに掛かる。
    既存コードに 1 件でも該当があれば、その PR と無関係でも、そのリポのすべての PR が止まる。このため、規則表の禁止 API を Praesidium へ移すよう提案するのは、
    対象のリポすべてで既存の使用が 0 件になってからにする (Odeum には `std::sto*` が 6 件ある)。
  - 根拠: Praesidium の native 解析は全域を要求すると Figmentum の 464 本や Pictor の 288 本が通らないため、変更範囲に限定された。
  - 担保: [gate — `cpp/rules/lib/git-diff.mjs` (変更行と変更ファイル。merge-base が取れなければ fail)。ヘッダを include する TU への展開 (`clang -MM`) は `cpp-changed-units.mjs` で行う (未実装。「未実装の担保」)]
  - 関係: RV-PRAESIDIUM-03 (native 解析の変更範囲) と揃える

---

## 担保マトリクス

- **記憶** = 本書と cpp-conventions スキル。**規則表** = §C9.5 の `cpp-rules.mjs` を hook と `cpp-build-policy` の両方で適用 (変更集合の規則 §C2.12・§C3.5・§C3.8 は `cpp-build-policy` だけ。§C9.5 (1))。「—」は該当なし。
- **REVIEW** 列の略号: CQ = `common/REVIEW_CODE_QUALITY.md` / VU = `common/REVIEW_VULNERABILITY.md` / VL = `local-app/REVIEW_VULNERABILITY_LOCAL.md` /
  DS = `common/REVIEW_DESIGN.md` / QA = `common/REVIEW_QUALITY.md` / H = harness 自体の検査 (REVIEW 行を持たない)。
- memory だけで担保する規約は §C6.2 と §C4.11 と §C6.10 (§C4.11 と §C6.10 の gate は「未実装の担保」)。`check-rule-ids.mjs` が実装されるまでは §C2.11・§C9.1・§C9.2 も実質 memory だけ (「未実装の担保」)。
- Revisor への提案のうち Praesidium に入らなかったもの (§C1.8 の `LoadLibrary`、§C2.1 の追加関数、§C2.3 の optin.taint) と「未実装の担保」は担保に数えない。
  Praesidium に入った提案 (§C2.1 の `alloca` と幅の無い scanf、§C2.10 / §C3.6 の変更ヘッダの解析、§C6.4 の `cplusplus`) は担保に数える (「Revisor への提案」)。
  `[[clang::nonblocking]]` は推奨でゲート外。

| 規約 | 記憶 | フック | ゲート | REVIEW |
|---|---|---|---|---|
| C1.1 | 本文 | 規則表 (無制約 template) | 規則表 | CQ |
| C1.2 | 本文 | 規則表 (`enable_if\|void_t`) | modernize-use-constraints、規則表 | CQ |
| C1.3 | 本文 | — | -Wreturn-type (エラー化 §C4.3)、否定 static_assert | CQ |
| C1.4 | 本文 | 規則表 (concepts.h 以外の concept) | 規則表、Anatomia membership | CQ |
| C1.5 | 判定表 | 規則表 (I<Name> のメンバ) | 規則表、virtual-class-destructor、special-member-functions、-Wnon-virtual-dtor | DS |
| C1.6 | 本文 | 規則表 ((ptr,size)・vector 引数) | 規則表 (公開ヘッダ) | VU |
| C1.7 | 採否表 | 規則表 (modules・自作の coroutine) | SCAN_FOR_MODULES OFF、規則表 | CQ |
| C1.8 | 本文 | 規則表 (LoadLibrary) | 規則表、`<lib>_abi.h` static_assert | VL |
| C2.1 | 本文 | rules.mjs、規則表 | Praesidium の字句規則と baseline.h、規則表、-Wformat=2、unsafe-functions (既定・More)、cert-err34-c、cert-msc50-cpp、cert-err33-c | VU |
| C2.2 | 本文 | 規則表 (`std::sto*`) | cert-err34-c、規則表 | VU |
| C2.3 | 本文 | — | optin.taint.TaintedAlloc、コーパス再生 CTest、Praesidium native | VU |
| C2.4 | 本文 | 規則表 | 規則表、reflection CTest | VU |
| C2.5 | 本文 | 規則表 (注釈なし reinterpret_cast) | 規則表、pro-type-reinterpret-cast、casting-through-void、UBSan alignment | VU |
| C2.6 | 本文 | 規則表 (C スタイル・関数形式キャスト、`.size()` の狭化) | 規則表、cstyle-cast、readability-casting、境界層の strict warnings、implicit-integer-truncation | VU |
| C2.7 | 本文 | — | -Wsign-compare、UBSan、境界層の unsigned-integer-overflow | VU |
| C2.8 | 本文 | — | init-variables、pro-type-member-init、trivial-auto-var-init | VU |
| C2.9 | 本文 | — | debug / sanitizer preset の hardening | VU |
| C2.10 | 本文 | — | RV-PRAESIDIUM-03 (praesidium-config-sync CTest は未実装) | VU |
| C2.11 | REVIEW | — | — (check-rule-ids は未実装) | VU |
| C2.12 | 本文 | — | 規則表 (変更集合)、shader_layout CTest、glslc / spirv-cross 無しで FATAL | CQ |
| C2.13 | 本文 | 規則表 (u8path・変換 API) | 規則表、deprecated-declarations、cert-err33-c、日本語パス往復 CTest | CQ |
| C3.1 | 罠一覧 | 規則表 | 規則表 | QA |
| C3.2 | 本文 | 規則表 (tests の新しいファイルの `int main(`) | ergo_add_test、規則表 | QA |
| C3.3 | 本文 | — | CMake FATAL、`--no-tests=error` | QA |
| C3.4 | 本文 | — | Revisor 登録テスト 4 件 (+ ctest-asan-ubsan) | QA |
| C3.5 | 本文 | — | static_assert、規則表 (変更集合) | QA |
| C3.6 | 本文 | — | VERIFY_INTERFACE_HEADER_SETS | QA |
| C3.7 | 本文 | — | asan-ubsan / tsan preset、Revisor 登録 | QA |
| C3.8 | 本文 | — | fuzz_corpus CTest (例外も失敗)、規則表 (変更集合) | QA |
| C3.9 | 本文 | — | `ctest --build-and-test`、2 TU の ODR 検査 | QA |
| C3.10 | 本文 | — | preset でバックエンド明示、LABELS gpu | QA |
| C3.11 | 本文 | — | bit 一致ゴールデン、SIMD / scalar memcmp | QA |
| C3.12 | 本文 | — | augur contracts lint・inject check --strict・runtime check | QA |
| C4.1 | 本文 | 規則表 (`CXX_STANDARD`) | CMake configure (許可値 23)、規則表 | CQ |
| C4.2 | 本文 | 規則表 (target 個別 `/utf-8`・ソース内 NOMINMAX・`_USE_MATH_DEFINES` の配布) | 規則表、baseline リンク検査 (DEFER) | CQ |
| C4.3 | 本文 | — | verify preset の警告エラー化 | CQ |
| C4.4 | 本文 | — | `cmake --list-presets` 検査 | CQ |
| C4.5 | 本文 | 規則表 (GLOB・ディレクトリスコープ) | 規則表、consumer リンクテスト | CQ |
| C4.6 | 本文 | 規則表 (`CACHE BOOL "" FORCE`) | CMake FATAL、規則表 | CQ |
| C4.7 | 本文 | 規則表 (他リポの /src) | 規則表、DEFER の INCLUDE_DIRECTORIES 走査 (MODE に従う) | CQ |
| C4.8 | 本文 | — | package hub STRICT、NOTICES 照合、Praesidium の字句規則 (追跡ファイル) | VU |
| C4.9 | 本文 | 規則表 (OS マクロ・#if 数) | 規則表、android-ndk / ios configure | CQ |
| C4.10 | 本文 | 規則表 (ヘッダ内既定値マクロ) | 規則表、2 TU リンク検査 (設定値シンボル・detect_mismatch) | CQ |
| C4.11 | 本文 | — | — (clang と MSVC の両方で回す登録テストは未実装) | CQ |
| C5.1 | 本文・方針 | 規則表 (`std::string* err`) | 関数宣言の [[nodiscard]]、unused-return-value (CheckedReturnTypes)、-Wunused-result、test_common_expected、規則表 | CQ |
| C5.2 | 本文 | — | exception-escape、fuzz_corpus | VU |
| C5.3 | 本文 | — | exception-escape、noexcept-move / destructor / swap | CQ |
| C5.4 | 本文 | — | unused-result、unused-return-value | CQ |
| C5.5 | 本文 | — | unused-return-value (CheckedFunctions・CheckedReturnTypes) | CQ |
| C5.6 | §7 参照 | — | bugprone-empty-catch | CQ |
| C5.7 | 本文 | — | 契約テスト CTest | CQ |
| C5.8 | 本文 | — | asan-ubsan preset | VU |
| C5.9 | 本文 | 規則表 (`contract_assert`・契約マクロの副作用) | 規則表、`lorica_set_contract_semantic` の configure 検査 (Lorica) | CQ |
| C6.1 | 本文 | 規則表 (`new Impl`・`delete impl_`) | make-unique / make-shared、規則表 | CQ |
| C6.2 | 本文 | — | — | CQ |
| C6.3 | 本文 | — | 失敗注入 CTest、unix.Malloc | CQ |
| C6.4 | 本文 | 規則表 (ヘルパ外 `.release()`) | cplusplus.NewDelete* (cpp-tidy と Praesidium の解析パス)、規則表 | VU |
| C6.5 | 本文 | 規則表 (view 型メンバ) | dangling-gsl、dangling-handle、ASan、規則表 | VU |
| C6.6 | 本文 | 規則表 (Thread-safety 行欠落) | -Wthread-safety、tsan、規則表 | CQ |
| C6.7 | 本文 | 規則表 (instance() を error で表示) | 規則表 | DS |
| C6.8 | 本文 | 規則表 (trunc 直書き・remove_all) | 後方互換 fixture、失敗注入 CTest、規則表 | QA |
| C6.9 | 本文 | — | -Wnull-dereference、Praesidium native | CQ |
| C6.10 | 本文 | — | — (スキーマあり。各リポへの自動適用と合計検査は未実装) | CQ |
| C6.11 | 本文 | — | use-after-move | CQ |
| C7.1 | 本文 | — | 確保回数 CTest | CQ |
| C7.2 | 本文 (対象層の宣言) | 規則表 | 規則表 (ロジック層)、ゴールデン照合 | QA |
| C7.3 | 本文 | 規則表 | 規則表 (ロジック層の `now()`) | QA |
| C7.4 | 本文 | 規則表 (ロジック層の libm) | fp フラグ configure 検査、規則表、memcmp、ゴールデン照合 | QA |
| C8.1 | 本文 (I 接頭辞はレビュー) | — | readability-identifier-naming (変更行) | CQ |
| C8.2 | 共通マクロ表 | 規則表 (ヘッダの `using namespace`) | global-names-in-headers、macro-usage、規則表 | CQ |
| C8.3 | 本文 | 規則表 (位置初期化) | reorder-init-list、規則表 | CQ |
| C8.4 | 本文 | 規則表 (宣言したリポのみ) | 規則表、-Wformat=2 | CQ |
| C8.5 | 本文 | 規則表 (third_party の include) | 規則表 (許可リスト)、§C3.6 | DS |
| C8.6 | 本文 | — | modernize-use-std-numbers | CQ |
| C8.7 | 本文 | — | Anatomia membership とレイヤ検証 (`Domain:` の行の検査は未実装) | DS |
| C8.8 | 本文 | 規則表 (3,000 行以上のファイル) | 規則表 | CQ |
| C8.9 | 本文 | — | Anatomia membership とレイヤ検証、consumer リンクテスト、§C4.7 | DS |
| C9.1 | 本文 | — | — (check-rule-ids.mjs は未実装) | H |
| C9.2 | Castra の cpp-conventions スキル・委託 template | — | — (check-rule-ids.mjs は未実装) | H |
| C9.3 | 本文 | — | cpp-format、cpp-tidy | H |
| C9.4 | 本文 | 規則表 (NOLINT の形式、MSVC 以外の抑制)、rules.mjs | 規則表、Praesidium の `native.analysis-suppression` | CQ |
| C9.5 | — | Castra の cpp-convention-check.mjs | cpp-build-policy (disable は抑制できる規則だけ) | H |
| C9.6 | 本文 | — | git-diff.mjs (変更行・変更ファイル。TU への展開は未実装) | H |

---

## 既存コードへの適用方針

- **原則は変更範囲だけに適用する** (§C9.6、Praesidium の native 解析と同じ方針。Praesidium の字句規則はリポ全体に掛かる)。
  - gate を適用するのは変更行・変更 TU・変更ヘッダを include する TU に限り、既存コードへは遡らない。
  - 既存ファイルを変更するときは、変更した宣言・関数・行に §C を適用する。ファイルに 1 行触れたことを理由にファイル全体の是正は求めない。
- **新規 target** (main の target 一覧との差分で判定) は全 §C に準拠させる。
- **C++23 化前の免除**: 下の手順 3 が終わっていないリポで追加する新規ファイルに限り、標準の引き上げを要する §C を免除する。
  対象は、そのリポの今の標準で使えない言語・ライブラリ機能を要する部分に限る。C++17 のリポ (Ergo の大半の target) では
  §C1.1〜§C1.4・§C3.5 (concept / requires。代わりに static_assert で契約を書く)、§C1.6 の span (string_view は C++17 で使えるので対象外)、
  §C2.4 の std::endian、§C2.5 の bit_cast (static_assert と memcpy で代替)、§C2.7 の std::cmp_*、§C2.13 の char8_t 経由の変換、§C8.3 の指示付き初期化子、
  §C8.6 の std::numbers / `<bit>`。§C5.9 の契約は免除しない (Lorica の契約は C++17 から使える)。
  C++20 のリポ (Ludellus-Native) は免除の対象になる §C が無い。
  手順 3 が終わった時点で免除は消える (`ludiars_cxx_usage` をリンクした target はすべて C++23 になるため)。
- **一括移行は機械的な変更だけを含む専用 PR に限り、ロジックの変更を混ぜない。**
  1. 全体を再整形し、`.git-blame-ignore-revs` を更新する。
  2. `ludiars_cxx_warnings` のリンクへ移行する。target ごとに警告をゼロにし「準拠 target 一覧」に追加する (ラチェット)。
  3. `ludiars_cxx_usage` を導入し、C++23 へ引き上げる。
- **Ergo の C++17 → C++23 化は決定済みで、単独の PR で行う** (当初は C++20 化として決め、2026-12-21 に C++23 へ変更した)。
  - 内容: トップの `CMAKE_CXX_STANDARD 17` を削除し全 target に `ludiars_cxx_usage` を PUBLIC でリンク / 686・715・1051・1099 行の個別指定と target 個別の `/utf-8`
    (`ergo_render` の PUBLIC /utf-8 を含む) を削除 / u8path の 25 件を §C2.13 の `path_from_utf8` へ置換 (deprecated が準拠 target の verify でエラーになるため同じ PR の機械的変更とする) /
    `cmake_minimum_required` を 3.24 へ上げる (§C3.6)。
  - 確認: Ergo の全 CTest、Ludellus-Native の native ビルドと ctest、AdventureCube と KuzuSurvivors のリンク (ホスト側 pin 更新 PR の登録テスト)。
    `-ffp-contract=off` がホストへ伝播することを PR 本文に明記する。u8 リテラルは 0 件なので char8_t による破壊は小さい。
- **Ergo の `.github/workflows/ci.yml` は削除と決定済み** (RULE_TEST §1)。削除前に、全ジョブを Revisor 登録テストへ移す。
  - (a) `build-and-test` (windows-latest の MSVC Release + ctest) は §C3.4 の `ctest` に移す。`ERGO_AUDIO_BACKEND=dummy` は §C3.10 に従い verify preset で明示指定する。
  - (b) `unity-package-core` (`dotnet test tests/unity_packages/Ergo.Packages.Core.Tests.csproj`) は C++ 以外のテストだが、`unity-package-core` [code, test] として別に登録する。
  - 登録して読み戻したことを確認してから ci.yml を削除する。ci.yml に sanitizer の構成は無いので、§C3.7 の `asan-ubsan` preset と `ctest-asan-ubsan` は新しく作る。
    Ergo 側の実作業は別 PR で行う。
- **推奨する順序**:
  1. AIFormat に本書、`cpp/` のツール設定、規則表を置く。RULE_CODE の「運用」と §17 から本書を参照する。
     §C9.1 の `scripts/check-rule-ids.mjs` を作る。
  2. Ergo に preset、`ludiars_cxx_warnings`、compile_commands を入れる (標準と動作は変えない)。
  3. `ludiars_cxx_usage` を入れて C++23 に引き上げる。
  4. Lorica を取り込み (§C5.9)、`ergo/common` に共通部品を置く: `expected.h` (自前最小実装 + alias 判定)、`ByteReader` / `take_bytes`、`narrow`、`UniqueHandle`、注釈付き `Mutex`、共通マクロ、
     決定的 RNG と決定的 libm (多項式近似)、`parse_double`、`path_from_utf8` / `widen` / `narrow_utf8`、`atomic_write_file`。
  5. Ergo に `praesidium.json` を置き、Revisor へ登録テストを登録し、`ci.yml` を削除する。
  6. 是正 Issue を消化する。
- **既に分かっている違反は是正 Issue として登録する** (規約で一括修正は求めない)。
  - Ergo: `sound/audio_engine.cpp` の mixVoices と setOutputCallback / `render/stage_renderer.cpp` の途中失敗時リークと vkMapMemory 未検査 /
    `custos/http_server.cpp` の Content-Length / `sound/audio_decoder.cpp` の seekg と struct への直接 read / `math/pool.h` の destroy /
    `log/log.cpp` のデータ競合 / `math/vec.h` の z() / `particle/particle_system.cpp` の seed / `math/batch.h` の bit 一致宣言と dot_f32 の順序不一致、
    ヘッダ内 `ERGO_MATH_SIMD` 既定値 / `io/file.cpp` の to_fs / `scene/scene.cpp` の ifstream 直渡し・trunc 直書き・version 未検査。
  - Ergo と Ludellus-Native の双方: `shaders/particle_*.comp` の `struct Particle` 二重定義、glslc が無いときのスキップ。
  - Ludellus-Native: msquic の例外境界と二重 delete / `datagram.cpp:32` の uint16 切り詰め / FORCE OFF・テストのスキップ・`/src` の include・third_party の借用 /
    mediapipe ローダ (相対パスへの縮退、`LoadLibraryW`、ABI ミラーの重複) / MultiByteToWideChar ラッパ 5 つの集約 /
    `artifact_store.cpp` の remove_all → rename / `player_link.cpp` の既定値への化け / `hot_file.h` の書きかけ読み込み /
    world 層の libm 直接呼び出し / `suika/game.h` の next_int の off-by-one。
  - 改名系: mini-gtest の改名と NOTICES の訂正、`BIND_VAR` の改名、`ERGO_AUDIO_BACKEND` の既定値。

## Revisor への提案

本書の採択時に Revisor へ次の 5 件を提案した。状態は 2026-11-08 の決定と Revisor の実装 (`Revisor/spec/feature/praesidium.md` RV-PRAESIDIUM-06 の一覧) による。
**Praesidium に入らなかった分は §C9.5 の規則表と cpp-tidy (clang-tidy) が担保し**、その §C の担保に Praesidium の pass を数えない (§C2.11)。

1. 禁止 API の拡張 (§C2.1) — 一部実装。`alloca` 系は `native.stack-allocation`、幅の無い文字列変換 (`%s` / `%[` など) を書式に持つ scanf 系は
   `native.unbounded-scan` として Praesidium に入った。残り (`strncpy`、`strtok`、幅付きを含む scanf 系の全体、`atoi` 系、`std::sto*`、`rand/srand`) は
   Praesidium に足さず、規則表 (`cpp-build-policy` の変更範囲ゲート) に残す (2026-11-08 の決定)。Praesidium の字句規則はリポ全体に掛かるので、
   既存の使用が 1 件でもあるとそのリポの全 PR が止まる (§C9.6。Odeum に `std::sto*` が 6 件)。
2. tripwire の追加 (§C2.1、§C1.8) — 非リテラル書式の printf 系は、解析するユニットでは警告パスの `-Wformat=2` で拒否される。
   `LoadLibrary(A|W)` は 1 と同じ理由で規則表に残す。
3. ヘッダの解析 (§C2.10、§C3.6) — `covers` の一覧ではなく、変更ヘッダを自動で main file として解析する形で実装された (RV-PRAESIDIUM-03)。
   残る穴は、どのユニットもインスタンス化しないテンプレートの本体 (§C2.3) と、RV-PRAESIDIUM-03 の既知の穴の一覧。
4. analyzer の checker 集合への `optin.taint.*` の追加 (§C2.3) — 見送り。checker の名前が clang の版で変わり、未知の名前は全ユニットを落とすため。
5. `cplusplus.NewDelete*` の追加 (§C6.4) — 実装済み。checker 集合に `cplusplus` が明示された。§C6.4 の担保に数える。

## 未実装の担保

次の担保は本文に書いたが、まだ実装していない。**実装されるまで担保に数えず**、該当 §C は memory (レビュー) と残りの手段で担保する。
各項目は Issue で追跡し、実装したらこの一覧から消して担保マトリクスを更新する。

1. `AIFormat/scripts/check-rule-ids.mjs` (§C9.1 / §C9.2 / §C2.11) — §C の ID の重複、参照する §N の実在、REVIEW 列との対応、
   規則表の各規則が実在する §C を指すこと、スキルの参照切れを検査する。推奨する順序 1 で作る。
2. `AIFormat/scripts/cpp-changed-units.mjs` (§C9.6) — 変更ヘッダを include する TU を `clang -MM` (compile_commands.json) で展開する。
   現在の変更集合は `cpp/rules/lib/git-diff.mjs` が変更行と変更ファイルだけを集めている。
3. GenericTaint の Config (§C2.3) — recv / read / fread を taint source にする設定。LLVM 19 では alpha
   (`clang-analyzer-alpha.security.taint.GenericTaint`) なので、LLVM 20 以降へ上げるときに `cpp/.clang-tidy` へ入れる。
4. clang-tidy の名前で禁止 API を足す設定 (§C2.1) — `bugprone-unsafe-functions.CustomFunctions` は LLVM 20 以降の option。
   それまでは規則表と Praesidium tripwire が担保する。
5. `praesidium-config-sync` CTest (§C2.10) — 変更 TU の `praesidium.json` の `standard` / `includes` / `defines` を Ninja preset の
   compile_commands.json と照合する (§C2.10 の `defines` の例外を含む)。それまでは Praesidium の fail-closed (未登録の変更 TU と、見えるユニットの無い変更ヘッダ) と
   レビューが担保する。
6. clang と MSVC の両方で回す登録テスト (§C4.11) — verify preset を clang と MSVC (cl.exe) の両方でビルドし、テストを通す。
   それまでは、どちらで確かめたか (確かめていない側は未実施) を検証結果に書き、レビューが担保する。
7. `Domain:` の行の検査 (§C8.7) — 新しい C++ のファイルに `Domain: <name>` の行が無い場合と、`membership` と食い違う場合を検出する。
   規則表は「新しいファイルかどうか」を検査に渡しておらず、`spec/domains/` も読まない。それまではレビューが担保する。
8. Android と iOS での契約の確認 (§C5.9 (7)) — Lorica は macOS で契約のテストを実行し、Android 向けにはビルドだけを確かめている。
   iOS 向けのビルドは Lorica の CI に定義があるが、2026-12-25 時点で 1 度も実行できていない (macOS ランナーを取得できなかった)。
   実機やエミュレータでの違反時の停止と、複数モジュールで 1 つのランタイムを共有する動作は、これらを対象にするリポの登録テストで確かめる。
   それまでは未確認。
9. 配布する構成の評価方式の検査 (§C5.9 (3)) — release の preset の target が `enforce` か `quick_enforce` であることを configure で確かめる。
   それまではレビューが担保する。
10. メモリの宣言の検査 (§C6.10) — スキーマで形を検査できる。各リポの登録テストへの組み込み、名前と対象環境の照合、実効上限・合計・同時ピーク、
    実装との一致、回収・借用の検査は未実装。Augur への導入まではレビューで確認し、実行していない検査は未確認とする。
11. `const` の付け忘れの検査 (§C6.11) — 変えた行だけを対象にする検査が要る。それまではレビューが担保する。

## 採らなかった論点

- **constexpr 既定と consteval / constinit の使い分け**: 根拠に誤りがあり (bind_dummy.cpp:7 は機能トグル)、中身は RULE_CODE §6・§19 と §C8.6 の言い換え。
- **ヘッダのインライン実装を抑え PCH / unity build を使う**: 「数行」の基準が判定できず、Vulkan を公開 API にする Pictor と両立しない。windows.h の禁止は §C4.9・§C8.5、設定マクロ問題は §C4.10 へ移した。
- **浮動小数の比較は EXPECT_NEAR に限る**: 判定できず、FLOAT_EQ を ULP 比較へ変えると既存 194 件の意味が変わる。罠一覧 (§C3.1) に統合し、決定性は bit 一致 (§C3.11) で扱う。
- **新規 .cpp を必ず Praesidium に登録する**: Praesidium が既に fail-closed で強制しており重複。
- **ベンチを基準値と比べて PR の gate にする**: 共有ホストのゆらぎで不安定に落ちる。まずはゲートにしない参考レポートから。
- **misc-const-correctness を全体の gate にする**: check のノイズが既存ファイル全体の修正を強いる。const 既定は、新しく書く行と変える行だけを対象に §C6.11 で採った (2026-12-31)。
- **ホットパスでの std::function 禁止**: 証拠の呼び出し頻度が低く実害が無い。要素単位の間接呼び出しは §C1.5 (ERGO_HOT 内のループ) で押さえる。
- **praesidium.json 全体を自動生成し、全 TU のずれを gate で落とす**: compile_commands がプラットフォームや option で変わり不安定。Praesidium の fail-closed で足り、生成スクリプトは任意の道具に留める。変更 TU だけの照合は §C2.10 で行う。
- **レイヤ順を CMake の依存グラフで gate にする**: Ergo には `ergo_<domain>` 間の依存が既に多数ある。order / allow の宣言は Ergo 側 spec/domains の課題。
- **ロジック層を固定小数点に限る**: 決定性は §C7.4 のフラグ・libm 集約・評価順序で確保でき、既存の float ロジックの全面書き換えを強いる必要はない。
- **個別に削ったもの**: `-Wpedantic` (`##__VA_ARGS__` で大量警告) / `pro-bounds-*`・`owning-memory`・`no-malloc`・`modernize-use-nodiscard`・`misc-const-correctness`・`concurrency-mt-unsafe` /
  `modernize-avoid-c-arrays` を §C1.6 の担保にすること / `cert-msc32-c`・`cert-msc51-cpp` (固定 seed と逆向き) / Praesidium へのスタイル規則の混入 /
  std::format の必須化と ostringstream の禁止 (Apple の deployment target を規約で決めることになる) / ALIAS リンクの必須化 / 「前回よりテスト数が減ったら fail」/
  CTest の LABELS を Anatomia ドメインと一致させること (Revisor は LABELS を読まない) / interface と concept の二重定義 (static_assert によるミラー) /
  render スレッド全体のブロッキング禁止 / Vulkan ハンドルのデストラクタ即時解放 (frames-in-flight と衝突) / baseline を 1 target のまま PUBLIC か PRIVATE を選ぶ案 (どちらでも §C4.1 か §C4.3 と矛盾するので 2 つに分割した)。

---

## なぜ？

- C++ は「コンパイルが通る」ことが正しさの証拠にならない。UB・ODR 違反・toolchain 差は、型 (concept、Expected、ビュー型) とビルド設定 (baseline、警告、fp フラグ) で
  書いた時点に止めるのが最も安い。
- Revisor の Praesidium は変更 TU と変更ヘッダを解析するが、インスタンス化されないテンプレートや taint は見ない。書く側の規則表・clang-tidy・sanitizer・fuzz でその外側を覆い、Praesidium の pass を過信しない。
- ゲームのリプレイとサーバ照合は決定性が前提で、乱数・時計・浮動小数のどれか 1 つが漏れるとプラットフォームごとに結果が分かれる。決定性はテストで bit 一致を固定して初めて守れる。
- AI は記憶した規約を忘れ、Codex にはフックが効かない。だから hook と gate が同じ規則表を使い、記憶だけの規約を §C6.2・§C4.11・§C6.10 の 3 件に絞った (まだ実装していない担保は「未実装の担保」に分けて書く)。

## 運用 (規約の所在と強制)

本規約は次の 4 層で運用する。**本文の正本はこの `RULE_CODE_CPP.md` のみ** とし、他層は重複保持せず直接参照する。

| 層 | 役割 | 実体 |
|----|------|------|
| **正本** | single source of truth | この `AIFormat/cpp/RULE_CODE_CPP.md` |
| **ツール設定の正本** | 機械が読む設定 | [`cpp/`](./) (`.clang-format` / `.clang-tidy` / `.editorconfig` / `LudiarsCxxBaseline.cmake` / `rules/cpp-rules.mjs`、使い方は [`cpp/README.md`](./README.md))。各 C++ リポには版を書いた同期コピーを置く |
| **スキル** | C++ を書くときに手元へ出す窓口 | Castra の `cpp-conventions` スキル (`.claude/skills/cpp-conventions/SKILL.md`、本書への参照リンク。本文は写さず正本を読む)。`coding-conventions` からは 1 行のポインタだけ |
| **harness** | 機械的トリップワイヤ + 要点注入 | 規則表 (`cpp/rules/cpp-rules.mjs`) + C++ / CMake / シェーダ編集時の PostToolUse フック (Castra の `.claude/hooks/cpp-convention-check.mjs`)。同じ規則表を Revisor の `cpp-build-policy` gate も使う |

- レビュー時は、担保マトリクスの REVIEW 列 (CQ / VU / VL / DS / QA) が指す各レビューの C++ 項目で裏取りする
  ([`common/REVIEW_CODE_QUALITY.md`](../common/REVIEW_CODE_QUALITY.md)・[`common/REVIEW_VULNERABILITY.md`](../common/REVIEW_VULNERABILITY.md)・
  [`local-app/REVIEW_VULNERABILITY_LOCAL.md`](../local-app/REVIEW_VULNERABILITY_LOCAL.md)・[`common/REVIEW_DESIGN.md`](../common/REVIEW_DESIGN.md)・
  [`common/REVIEW_QUALITY.md`](../common/REVIEW_QUALITY.md)。Praesidium の結果の読み方は §C2.11)。
- 規約を変更したら、正本 → `cpp/` のツール設定と規則表 → 各リポのツール設定の同期コピーの順に更新する。§C 番号を変えたときは規則表の参照も同じ PR で直す (§C9.1)。
- RULE_CODE.md 第 II 部を変更したときは、本書の「関係」欄が指す §N がずれていないかを確認する。
