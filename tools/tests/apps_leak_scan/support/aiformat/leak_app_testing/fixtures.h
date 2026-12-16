#pragma once

#include "aiformat/common/file_io.h"
#include "aiformat/common/path_utf8.h"
#include "aiformat/common/process.h"
#include "aiformat/leak/github_repositories.h"
#include "aiformat/leak_cli/console.h"
#include "aiformat/testing/temp_directory.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <filesystem>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// leak checker の 3 つのアプリのテストが共有する補助: 一時ディレクトリに git
// リポジトリを作る関数と、 偽の gh (実際の GitHub へは接続しない)。
//
// 検出器に当たる形の値 (IP アドレス、PC のフルパスなど) はソースに直書きせず、部品をつないで作る。
// 直書きすると、この検査自体がこのリポジトリの差分に反応する。

namespace aiformat::leak_app_testing {

[[nodiscard]] inline bool contains(std::string_view text, std::string_view part) {
    return text.find(part) != std::string_view::npos;
}

// text の中に part が現れる回数。
[[nodiscard]] inline std::size_t count_of(std::string_view text, std::string_view part) {
    std::size_t count = 0;
    for (std::size_t position = text.find(part); position != std::string_view::npos;
         position = text.find(part, position + part.size())) {
        ++count;
    }
    return count;
}

// 一時ディレクトリの下の relative (区切りは `/`) の絶対パス (UTF-8)。
[[nodiscard]] inline std::string path_in(const testing::TempDirectory& root,
                                         std::string_view relative) {
    return common::path_to_utf8(root.path() / common::path_from_utf8(relative));
}

[[nodiscard]] inline std::string read_text(const std::string& path) {
    const auto bytes = common::read_file(common::path_from_utf8(path));
    EXPECT_TRUE(bytes.has_value()) << "cannot read a file written by the test target";
    return bytes ? *bytes : std::string();
}

// directory (一時ディレクトリからの相対) で git を実行する。失敗したらテストを失敗にする。
inline void run_git(const testing::TempDirectory& root, std::string_view directory,
                    const std::vector<std::string>& arguments) {
    const auto result = common::run_process(
        "git", arguments, common::ProcessOptions{.working_directory = path_in(root, directory)});
    ASSERT_TRUE(result.has_value()) << result.error().message;
    ASSERT_EQ(result->exit_code, 0) << result->standard_error;
}

// directory (一時ディレクトリからの相対) で git を実行し、標準出力から末尾の改行を除いて返す。
[[nodiscard]] inline std::string git_output(const testing::TempDirectory& root,
                                            std::string_view directory,
                                            const std::vector<std::string>& arguments) {
    const auto result = common::run_process(
        "git", arguments, common::ProcessOptions{.working_directory = path_in(root, directory)});
    EXPECT_TRUE(result.has_value()) << "cannot start git";
    if (!result) return {};
    EXPECT_EQ(result->exit_code, 0) << result->standard_error;
    std::string output = result->standard_output;
    while (output.ends_with('\n') || output.ends_with('\r')) output.pop_back();
    return output;
}

// origin を持つ空の git リポジトリを作る。
inline void make_repository(const testing::TempDirectory& root, std::string_view directory,
                            const std::string& origin) {
    root.make_directory(directory);
    run_git(root, directory, {"init", "--quiet"});
    run_git(root, directory, {"remote", "add", "origin", origin});
}

// 作業ツリーのファイルをすべて追跡対象にする (git ls-files に出るようにする)。
inline void track_all(const testing::TempDirectory& root, std::string_view directory) {
    run_git(root, directory, {"add", "--all"});
}

// 空のコミットを作る。利用者の git 設定 (署名、名前) に依存しない。
inline void commit(const testing::TempDirectory& root, std::string_view directory,
                   const std::string& message) {
    run_git(root, directory,
            {"-c", "commit.gpgsign=false", "-c", "user.name=AIFormat test", "-c",
             "user.email=aiformat-test@example.invalid", "commit", "--quiet", "--allow-empty", "-m",
             message});
}

// いまの HEAD を、リモートに届いた ref (origin/main) として記録する。ネットワークは使わない。
inline void publish(const testing::TempDirectory& root, std::string_view directory) {
    run_git(root, directory, {"update-ref", "refs/remotes/origin/main", "HEAD"});
}

// gh が返す 1 件のリポジトリの JSON。
[[nodiscard]] inline std::string repository_json(std::string_view name_with_owner,
                                                 std::string_view visibility,
                                                 std::string_view description = "") {
    const std::string_view name = name_with_owner.substr(name_with_owner.find('/') + 1);
    std::string json = R"({"name":")";
    json.append(name).append(R"(","nameWithOwner":")").append(name_with_owner);
    json.append(R"(","visibility":")").append(visibility);
    json.append(R"(","url":"https://github.com/)").append(name_with_owner);
    json.append(R"(","isArchived":false,"isEmpty":false,"description":")").append(description);
    json.append("\"}");
    return json;
}

[[nodiscard]] inline std::string inventory_json(std::span<const std::string> repositories) {
    std::string json = "[";
    for (std::size_t index = 0; index < repositories.size(); ++index) {
        if (index > 0) json.append(",");
        json.append(repositories[index]);
    }
    json.append("]");
    return json;
}

// 偽の gh。`gh repo list <organization>` と `gh repo view <name>` に、登録した JSON
// を返す。登録の無い 問い合わせは gh の失敗 (0 以外の終了)
// として返す。gh 以外のコマンド (git) は本物を実行する。
class FakeGh {
public:
    FakeGh() : state_(std::make_shared<State>()) {}

    void set_inventory(const std::string& organization, std::string json) {
        state_->inventories[organization] = std::move(json);
    }
    void set_view(const std::string& name_with_owner, std::string json) {
        state_->views[name_with_owner] = std::move(json);
    }
    // gh が失敗したときの stderr に当たる文言 (登録語の値が混ざった場合の確認に使う)。
    void set_failure_detail(std::string detail) { state_->failure_detail = std::move(detail); }

    // この FakeGh の登録を見て答える実行関数。FakeGh より長く生きてもよい。
    [[nodiscard]] leak::CommandRunner runner() const {
        return [state = state_](
                   std::string_view command, std::span<const std::string> arguments,
                   const leak::CommandOptions& options) -> leak::LeakExpected<std::string> {
            if (command != "gh") return leak::run_command(command, arguments, options);
            state->calls.emplace_back(arguments.begin(), arguments.end());
            if (arguments.size() >= 3 && arguments[0] == "repo") {
                const auto& answers = arguments[1] == "list" ? state->inventories : state->views;
                const auto found = answers.find(arguments[2]);
                if (found != answers.end()) return found->second;
            }
            return leak::make_failure(leak::LeakError::CommandFailed,
                                      "gh failed: " + state->failure_detail);
        };
    }

    // gh が呼ばれたときの引数 (呼ばれた順)。
    [[nodiscard]] const std::vector<std::vector<std::string>>& calls() const noexcept {
        return state_->calls;
    }

private:
    struct State {
        std::map<std::string, std::string> inventories{};
        std::map<std::string, std::string> views{};
        std::string failure_detail = "GraphQL: Could not resolve to a Repository.";
        std::vector<std::vector<std::string>> calls{};
    };

    std::shared_ptr<State> state_;
};

// アプリの実行ファイルを起動した結果。
struct ProgramResult {
    int exit_code = -1;
    std::string standard_output{};
    std::string standard_error{};
};

// program (実行ファイルのパス) を working_directory で起動する (Node のテストの spawnSync
// に当たる)。
[[nodiscard]] inline ProgramResult run_program(const std::string& program,
                                               const std::vector<std::string>& arguments,
                                               const std::string& working_directory) {
    const auto result = common::run_process(
        program, arguments, common::ProcessOptions{.working_directory = working_directory});
    EXPECT_TRUE(result.has_value()) << "cannot start the program under test";
    if (!result) return {};
    return ProgramResult{.exit_code = result->exit_code,
                         .standard_output = result->standard_output,
                         .standard_error = result->standard_error};
}

} // namespace aiformat::leak_app_testing
