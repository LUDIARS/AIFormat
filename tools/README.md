# tools — AIFormat の道具 (C++)

`scripts/` の Node 製の道具を C++ に移したもの。規約は [`cpp/RULE_CODE_CPP.md`](../cpp/RULE_CODE_CPP.md) と [`RULE_CODE.md`](../RULE_CODE.md)。

**いまの状態**: ビルド基盤、共通ライブラリ `aiformat_common`、leak checker のライブラリ `aiformat_leak`、差分を検査するライブラリ aiformat_stub_scan_core、6 つのアプリがある。もとの Node 版 (`scripts/` の leak checker、`repo-status`、`utf8bom`) は 2026-12-16 に削除した。本書の「Node 版」は削除した実装を指す。leak checker の使い方は [`scripts/LEAK_CHECKER.md`](../scripts/LEAK_CHECKER.md)。

## 必要なもの

| もの | 版 | 補足 |
|---|---|---|
| CMake | 3.24 以上 | preset を使う |
| Ninja | — | |
| C++20 のコンパイラ | GCC 13 / Clang 18 で確認 | |
| nlohmann_json | 3.11 以上 | Ubuntu: `nlohmann-json3-dev` |
| OpenSSL | 3.0 以上 | Ubuntu: `libssl-dev` (SHA-256 に libcrypto を使う) |
| GoogleTest | 1.12 以上 | Ubuntu: `libgtest-dev` (テストだけ) |
| git | — | テストが一時リポジトリを作る。実行時は git / gh を子プロセスで呼ぶ |

依存はホストのパッケージを `find_package` で探す。FetchContent も同梱もしない。

## ビルドとテスト

`tools/` で実行する。ビルドの出力先は `tools/build/<preset>/` に固定している。

```sh
cmake --preset ninja-dev
cmake --build --preset ninja-dev
ctest --preset ninja-dev
```

| preset | 何をするか |
|---|---|
| `ninja-dev` | Debug。日常の開発用。警告はエラーにしない |
| `verify` | RelWithDebInfo。警告をエラーにし、公開ヘッダが単体でコンパイルできることも確かめる |
| `asan-ubsan` | Debug + ASan / UBSan (§C3.7)。警告をエラーにする |

`asan-ubsan` は GCC でも Clang でも動く。Clang で configure すると、境界層 (`aiformat_common`、`aiformat_leak`、`aiformat_stub_scan_core` など) に符号なし整数の wraparound と暗黙の整数変換の検査 (§C2.6 / §C2.7) が加わる。この 2 つは Clang にしか無い。Clang には compiler-rt が要る (Ubuntu: `libclang-rt-18-dev`)。

```sh
CXX=clang++ cmake --preset asan-ubsan    # GCC で足りるなら CXX= は不要
cmake --build --preset asan-ubsan
ctest --preset asan-ubsan
```

Clang の追加の検査は、標準ライブラリと nlohmann/json のヘッダの中だけ `cmake/sanitizer-ignorelist.txt` で外している (どちらも定義された wraparound を意図して使う)。自分たちのコードはこの一覧に足さず、計算のほうを直す。

テストの絞り込みは ctest のラベルか名前で行う。名前は `<module>.<Suite>.<Test>`。

```sh
ctest --preset ninja-dev -L leak
ctest --preset ninja-dev -R 'leak\.Scanner\.'
```

規則表と整形の検査はリポジトリのルートで実行する。

```sh
node cpp/rules/cpp-rules.mjs . --base origin/main
clang-format --style=file --dry-run --Werror <file>...
```

`tools/.clang-format` と `tools/.clang-tidy` は `cpp/` の写しで、先頭の `# synced-from` が同期元を指す。直すときは `cpp/` の側を直して写し直す。

## 構成

```
tools/
  CMakeLists.txt  CMakePresets.json
  cmake/AiformatTargets.cmake      ターゲットを足す関数 (下記)
  cmake/sanitizer-ignorelist.txt   Clang の追加の検査から外すヘッダ
  include/aiformat/<module>/       公開ヘッダ
  src/<module>/                    実装と非公開ヘッダ
  apps/<name>/                     アプリ (main.cpp と CMakeLists.txt)
  tests/<module>/test_<unit>.cpp   ライブラリのテスト
  tests/apps_<name>/               アプリのテスト
  tests/support/                   テスト共通の補助 (TempDirectory)
  testing/process_probe/           プロセス実行のテストが起動する小さなプログラム
```

| ターゲット | 中身 |
|---|---|
| `aiformat_common` | Expected、失敗の型、UTF-8 / UTF-16 の文字列処理、SHA-256、JSON、ファイルの読み書き、プロセス実行、引数、環境変数 |
| `aiformat_leak` | `scripts/leak-checker/` の移植 (下記) |
| `aiformat_leak_scan` ほか 5 つ | アプリ。実行ファイル名は `aiformat-leak-scan`、`aiformat-public-leak-audit`、`aiformat-public-history-audit`、`aiformat-repo-status`、`aiformat-stub-scan`、`aiformat-utf8bom` |

`aiformat_leak` のヘッダと、移植元の対応:

| ヘッダ (`aiformat/leak/`) | 移植元 |
|---|---|
| `host_identifiers.h` | `leak-checker/host-identifiers.mjs` |
| `keyword_config.h` | `leak-checker/keyword-config.mjs` |
| `leak_exclusions.h` | `leak-checker/leak-exclusions.mjs` |
| `scanner.h` | `leak-checker/scanner.mjs` |
| `category_policy.h` | `leak-checker/category-policy.mjs` |
| `github_repositories.h` | `leak-checker/github-repositories.mjs` |
| `git_history.h` | `leak-checker/git-history.mjs` |
| `history_audit.h` | `github-public-history-audit.mjs` の `auditPublishedHistory` と `historyAuditExitCode` |
| `report_json.h` | 所見とレポートを Node 版と同じキーの JSON にする |

テストは移植元の `*.test.mjs` と 1 対 1 で、スイート名はファイル名、テスト名は元のテスト名を CamelCase にしたもの。各 `TEST` の上のコメントに元の名前を書いてある。移植元に無いテストは `*Boundary` / `*Parity` などの別スイートに分けている。

## 共通ライブラリの使い方

### 失敗は Expected で返す

例外は投げない。失敗し得る関数は `Expected<T, Failure<Code>>` を返す。`Failure` は種類 (`code`) と、利用者に見せる文言 (`message`) の組。

```cpp
#include "aiformat/common/file_io.h"
#include "aiformat/common/path_utf8.h"

namespace common = aiformat::common;

common::CommonExpected<std::string> read_config(std::string_view path_utf8) {
    auto bytes = common::read_file(common::path_from_utf8(path_utf8));
    if (!bytes) return common::Unexpected(bytes.error());   // 失敗をそのまま返す
    return std::move(*bytes);                                // 値は * か -> で取り出す
}
```

- `common::CommonExpected<T>` は `Expected<T, Failure<CommonError>>`、`leak::LeakExpected<T>` は `Expected<T, Failure<LeakError>>`。
- 失敗を作るのは `common::make_failure(CommonError::InvalidArgument, "...")` / `leak::make_failure(LeakError::..., "...")`。そのまま `return` できる。
- `value()` は無い。`has_value()` (または `if (result)`) で確かめてから `*result` を使う。確かめずに使うと契約違反で止まる。
- 外部由来の入力を読む公開入口は `noexcept` にし、本体を `common::guard_boundary(Code::Internal, [&] { ... })` に渡す。`catch (...)` を書くのはそこだけ。
- **失敗の文言に、入力の中身・パス・登録語の値を入れない。** 文言はそのまま stderr やレポートに出る。

### パスと文字列

- `std::string` は UTF-8。`std::filesystem::path` との変換は `path_from_utf8` / `path_to_utf8` / `path_to_generic_utf8` だけを使う。
- ファイルを読むのは `read_file(path, max_bytes)`、成果物を書くのは `atomic_write_file(path, bytes)`。
- `text.h` は JavaScript と同じ結果になる文字列処理 (小文字化、`trim`、UTF-16 の長さと順序など)。Node 版と出力を揃える必要があるところで使う。もとになる Unicode の表 (`src/common/unicode_tables.cpp`) は Node の結果から作って固定したもので、出所 (Node と Unicode の版) はそのファイルの先頭に書いてある。
- `sha256_hex(bytes)` は 16 進の小文字 64 桁を返す。

### プロセスを実行する

shell を通さない。引数は配列のまま渡す。作業ディレクトリは必ず指定する。

```cpp
#include "aiformat/common/process.h"

const std::vector<std::string> arguments = {"status", "--porcelain=v1", "-z"};
const auto result = common::run_process(
    "git", arguments, common::ProcessOptions{.working_directory = repository_utf8, .timeout = std::chrono::seconds{30}});
if (!result) {
    // 起動できない (ProcessStartFailed)、時間切れ (ProcessTimedOut) などは code で見分ける
} else if (result->exit_code != 0) {
    // 0 以外の終了は失敗ではなく、exit_code と standard_error で返る
}
```

leak checker の関数に渡す実行関数 (`leak::CommandRunner`) の既定は `leak::run_command` で、Node 版の `runCommand` と同じく 0 以外の終了を失敗にして stdout だけを返す。テストでは偽の実行関数を渡せる。

### JSON を読む

`common::Json` は `nlohmann::ordered_json` (キーの順序を保つ)。読むのは `parse_json`、書き出すのは `serialize_json` (既定は 2 文字の字下げで、`JSON.stringify(value, null, 2)` と同じ形。ただし小数で書かれた数と、`"10"` のような整数の形のキーの並びは Node と違う)。

```cpp
#include "aiformat/common/json.h"

const auto json = common::parse_json(text);
if (!json) return common::Unexpected(json.error());
if (!json->is_object()) return common::make_failure(common::CommonError::InvalidJson, "Expected an object.");
const auto found = json->find("limit");
if (found != json->end() && found->is_number_unsigned()) {
    const auto limit = found->get<std::uint64_t>();
}
```

nlohmann の `at()`、型の合わない `get<T>()`、`operator[]` (const で無いキー) は例外を投げるか契約違反になる。**型を確かめてから取り出す**。`find` と `is_*` を使う。

### 引数と環境変数

`main` では `common::main_arguments(argc, argv)` で UTF-8 の引数を得る (Windows の ANSI の `argv` は使わない)。数値は `parse_non_negative_integer`、順に読むのは `ArgumentCursor`。環境変数は `environment_variable(name)`。

## アプリを足す・移すとき

自分のアプリのディレクトリ (`apps/<name>/` と `tests/apps_<name>/`) だけを触れば済むようにしてある。

```cmake
# apps/<name>/CMakeLists.txt
aiformat_add_app(aiformat_<name> OUTPUT_NAME aiformat-<name>
  SOURCES main.cpp options.cpp
  LIBS aiformat_common aiformat_leak)

# tests/apps_<name>/CMakeLists.txt
aiformat_add_test(apps_<name>_options MODULE apps_<name>
  SOURCES test_options.cpp
  LIBS aiformat_common)
```

- ソースは 1 つずつ書く (`file(GLOB)` は使わない)。
- テストに `main` は書かない (`GTest::gtest_main` を使う)。一時ディレクトリは `aiformat/testing/temp_directory.h` の `TempDirectory`。
- アプリの実行ファイルをテストから起動するときは、`DEFINITIONS "NAME=$<TARGET_FILE:aiformat_<name>>"` でパスを渡し、`run_process` で起動する。
- stderr へ直接書いてよいのはアプリの `main` 側だけ。ライブラリは失敗を Expected で返す (§C8.4)。
- 新しいライブラリは `aiformat_add_library(<target> SOURCES ... PUBLIC_HEADERS ... [BOUNDARY])`。外部由来の入力を読むものは `BOUNDARY` を付ける (§C2.6 の厳しい警告が付く)。

## アプリの使い方

ビルドした実行ファイルは `tools/build/<preset>/apps/<name>/` にできる。

| 実行ファイル | 引数 | 終了コード |
|---|---|---|
| `aiformat-leak-scan` | `<scan [repo_path] \| list \| add <keyword...> \| remove <keyword...>> [--config <path>] [--show-content] [-v\|--verbose]` | 0 / 1 (ゲートを落とす所見) / 2 (使い方の誤り、失敗) |
| `aiformat-public-leak-audit` | `--org <organization> [--org ...] --workspace <path> [--target-org <organization> ...] [--keywords-file <path>] [--json] [--output <path>] [--verbose]` | 0 / 1 / 2 (監査を終えられなかった、使い方の誤り) |
| `aiformat-public-history-audit` | `--org <organization> [--org ...] --workspace <path> --keywords-file <path> [--json] [--output <path>] [--limit <count>] [--verbose]` | 0 / 1 / 2 |
| `aiformat-repo-status` | `[--all] [-v\|--verbose] [--json]`。ワークスペースの場所は環境変数 `LUDIARS_BASE` で渡す | 0 / 1 (場所が未設定、読めない) |
| [`aiformat-stub-scan`](../spec/feature/stub-scan.md) | `[--base <commit>]`。既定は HEAD。未追跡ファイルは先に `git add -N` する | 0 / 1 (追加行に未完成の印) / 2 (引数、検査または出力の失敗) |
| `aiformat-utf8bom` | `<directory> [--dry-run] [--force] [--ext <.a,.b>]` | 0 / 1 (使い方の誤り、ディレクトリを読めない) |

- leak checker の 3 つの説明は [`scripts/LEAK_CHECKER.md`](../scripts/LEAK_CHECKER.md) にある。
- `aiformat-leak-scan` の browser の GUI (`serve`、`--port`) は移していない。
- `aiformat-utf8bom` はファイルを新しいファイルで置き換えて書く。許可ビットは写すが、所有者、ハードリンク、
  拡張属性は引き継がない。Node 版にあった busy のときの再試行は無い。
- `aiformat-repo-status` は、Node 版が `git status --porcelain` の 1 行目の空白を落として数え間違えていた点を直してある。

## Node 版と変えたところ

公開関数の結果 (検出の有無、id、ハッシュのラベル、レポートの形) は Node 版と同じにしてある。次は意図して変えた。

- 走査の順序はディレクトリごとに名前順 (Node 版は OS が返す順)。
- 小文字化はロケールに依存しない (Node 版は `toLocaleLowerCase` で、実行環境のロケールを見る)。
- 置換後の id は文字どおりに入る (Node 版は `String.prototype.replace` の `$&` などを解釈する)。
- 設定の `categories` の未知のキーは必ず拒否する (Node 版は `constructor` などを見逃す)。
- 失敗の文言に、読めなかったファイルやディレクトリのパスを入れない。
- 外部プロセスの出力の上限は 256 MiB (Node 版は既定の 1 MiB)。

## Windows

Windows 用のソース (`*_win.cpp` と、`path_utf8.cpp` / `atomic_write_file.cpp` の Windows の分岐) は書いてあるが、**Windows でビルドも実行もしていない**。確かめたのは、Linux 上の MinGW-w64 (GCC 13) で構文と型の検査 (`-fsyntax-only`) が通ることだけ。Windows で使う前に、MSVC でのビルドとテストが必要。
