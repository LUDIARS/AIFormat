#pragma once

#include "aiformat/common/error.h"

#include <nlohmann/json.hpp>

#include <string>
#include <string_view>

namespace aiformat::common {

// キーの順序を保つ JSON 値。Node 版のレポート (JSON.stringify) とキーの並びを揃えるために
// ordered_json を使う。
using Json = nlohmann::ordered_json;

// JSON.parse と同じ範囲を受け付ける。BOM 付き・不正な UTF-8・末尾のごみは InvalidJson。
// 失敗の文言に入力の一部を含めない (設定ファイルには登録語が入っている)。
// 例外を投げない読み方: is_string() などで型を確かめてから get_ref<const std::string&>()
// で取り出す。
[[nodiscard]] CommonExpected<Json> parse_json(std::string_view text) noexcept;

// JSON.stringify(value, null, indent) と同じ形の文字列を返す (indent が 0 以下なら 1 行)。
// 値の中の不正な UTF-8 は U+FFFD に置き換える。次の 2 点は JSON.stringify と違う
// (レポートには現れない形):
// - 小数点や指数を付けて書かれた数は浮動小数のまま出す (`1e3` は Node では `1000`、ここでは
// `1000.0`)。
// - キーは読んだ順・足した順のまま出す (Node は `"10"`
// のような整数の形のキーを数の順で先頭に並べ替える)。
[[nodiscard]] CommonExpected<std::string> serialize_json(const Json& value,
                                                         int indent = 2) noexcept;

} // namespace aiformat::common
