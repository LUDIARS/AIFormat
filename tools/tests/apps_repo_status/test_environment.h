#pragma once

#include <string>

// テストのプロセスの環境変数を書き換える補助。このテストは次の 2 つのために使う。
// - 子プロセスとして起動する aiformat-repo-status に LUDIARS_BASE を渡す
//   (aiformat::common::run_process は環境変数を引き継ぐだけで、指定する手段を持たない)。
// - テストが呼ぶ git を、利用者の git 設定 (~/.gitconfig など) から切り離す。
// OS ごとの実装は test_environment_posix.cpp / test_environment_win.cpp にあり、CMake で選ぶ
// (§C4.9)。CTest は TEST 1 件を 1 プロセスで実行するので、書き換えはほかのテストに漏れない。

namespace aiformat::repo_status::testing {

// name を value にする。成功したら true。
[[nodiscard]] bool set_environment_variable(const std::string& name, const std::string& value);

// name を未設定にする。成功したら true。
[[nodiscard]] bool unset_environment_variable(const std::string& name);

} // namespace aiformat::repo_status::testing
