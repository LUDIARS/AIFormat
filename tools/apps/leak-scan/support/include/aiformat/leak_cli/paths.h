#pragma once

#include "aiformat/common/error.h"
#include "aiformat/common/macros.h"

#include <string>
#include <string_view>

// Node 版の CLI が使っていたパスの操作 (path.resolve / path.basename / path.join / existsSync)
// に当たる関数。パスはすべて UTF-8 の文字列で受け渡しする。

namespace aiformat::leak_cli {

// path.resolve(path) に当たる: 現在の作業ディレクトリを基準にした絶対パスにし、`.` と `..`
// と末尾の区切りを落とす。 空の文字列は現在の作業ディレクトリになる。シンボリックリンクは辿らない。
// 失敗の文言にパスを含めない。
[[nodiscard]] common::CommonExpected<std::string> resolve_path(std::string_view path) noexcept;

// existsSync(path) に当たる: 何かがあれば true (シンボリックリンクは辿る)。調べられないときは
// false。
[[nodiscard]] bool path_exists(std::string_view path);

// path.join(directory, name) に当たる (name は 1 つの名前)。
[[nodiscard]] std::string join_path(std::string_view directory, std::string_view name);

// path.basename(path) に当たる。Windows では `\` と `/` の両方を区切りとして扱う。
// 戻り値は path の一部を指す。
[[nodiscard]] std::string_view base_name(std::string_view path AIFORMAT_LIFETIMEBOUND) noexcept;

// 実行中のプログラムの実行ファイルがあるディレクトリ (Node 版の `__dirname` に当たる)。
[[nodiscard]] common::CommonExpected<std::string> executable_directory() noexcept;

} // namespace aiformat::leak_cli
