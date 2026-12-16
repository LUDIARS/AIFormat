#include "aiformat/common/macros.h"

#include <cstdio>
#include <cstdlib>

// aiformat のライブラリが標準エラーへ直接書く唯一のファイル (§C8.4 の共有ロガーに当たる)。
// ライブラリは通常の失敗を Expected で返し、ここには書かない。書くのは契約違反 (プログラムの誤り)
// だけ。

namespace aiformat::common::detail {

void contract_violation(const char* condition, const char* file, int line) noexcept {
    // condition はソース上の式の文字列で、実行時の値 (登録語など) を含まない。
    static_cast<void>(
        std::fprintf(stderr, "aiformat: contract violation: %s (%s:%d)\n", condition, file, line));
    static_cast<void>(std::fflush(stderr));
    std::abort();
}

} // namespace aiformat::common::detail
