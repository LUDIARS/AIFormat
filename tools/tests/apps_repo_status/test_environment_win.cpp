#include "test_environment.h"

#include <stdlib.h>

// Windows ではビルドも実行もしていない (tools/README.md の「Windows」)。
// 値は ANSI コードページで渡るので、ASCII でないパスを渡すテストは Windows で確かめ直す。

namespace aiformat::repo_status::testing {

bool set_environment_variable(const std::string& name, const std::string& value) {
    // 空の値は「未設定にする」の意味になるので、設定としては受け付けない。
    if (value.empty()) return false;
    return ::_putenv_s(name.c_str(), value.c_str()) == 0;
}

bool unset_environment_variable(const std::string& name) {
    return ::_putenv_s(name.c_str(), "") == 0;
}

} // namespace aiformat::repo_status::testing
