#pragma once

#include "aiformat/leak/error.h"
#include "aiformat/leak/keyword_config.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

// GitHub のリポジトリの一覧 (gh) と、ワークスペースの checkout (git) を扱う。
// 移行元: scripts/leak-checker/github-repositories.mjs。
//
// 非公開リポジトリの名前は秘密として扱う。レポートには名前を出さず、redacted_repository_label
// のラベルを出す。

namespace aiformat::leak {

enum class Visibility : std::uint8_t { Public, Private, Internal };

[[nodiscard]] std::string_view to_string(Visibility visibility) noexcept;

struct Repository {
    std::string name{};
    std::string name_with_owner{};
    Visibility visibility = Visibility::Private;
    std::string url{};
    bool is_archived = false;
    bool is_empty = false;
    std::string description{};
};

// `gh repo list --json ...` の出力 (JSON の配列) を検証して読む。失敗は
// InvalidRepositoryInventory。
[[nodiscard]] LeakExpected<std::vector<Repository>> parse_repository_inventory(
    std::string_view standard_output, std::string_view organization) noexcept;

struct CommandOptions {
    // 作業ディレクトリ (UTF-8)。空なら現在の作業ディレクトリ。
    std::string working_directory{};
    std::chrono::milliseconds timeout = std::chrono::seconds{120};
};

// 外部コマンドを実行して stdout を返す関数。テストでは偽物に差し替える。
using CommandRunner = std::function<LeakExpected<std::string>(
    std::string_view command, std::span<const std::string> arguments,
    const CommandOptions& options)>;

// git / gh を shell を介さずに実行し、stdout を UTF-8 (不正なバイト列は U+FFFD) で返す。
// - CommandStartFailed: 起動できない。文言は "Cannot start <command>: <理由>"
// - CommandTimedOut: 時間内に終わらない。文言は "Cannot start <command>: timed out."
// - CommandFailed: 0 以外で終わった。文言は "<command> failed: <stderr
// の前後の空白を落としたもの、無ければ exit N>" 文言の stderr
// は登録語の値を含み得る。レポートへ載せる前に redact_keyword_values を通す。
[[nodiscard]] LeakExpected<std::string> run_command(std::string_view command,
                                                    std::span<const std::string> arguments,
                                                    const CommandOptions& options = {}) noexcept;

// `gh repo list <organization> --limit 1000 --json ...` を実行して読む。command_runner が空なら
// run_command。
[[nodiscard]] LeakExpected<std::vector<Repository>> list_organization_repositories(
    std::string_view organization, const CommandRunner& command_runner = {}) noexcept;

// `gh repo view <name_with_owner> --json ...` を実行して読む
// (改名されたリポジトリの今の名前が分かる)。 gh が何も出さなかったときは nullopt。
[[nodiscard]] LeakExpected<std::optional<Repository>> view_repository(
    std::string_view name_with_owner, const CommandRunner& command_runner = {}) noexcept;

// "private-repository:" + SHA-256(小文字にした名前) の先頭 12
// 桁。名前そのものを出さずにリポジトリを指す。
[[nodiscard]] LeakExpected<std::string> redacted_repository_label(
    std::string_view name_with_owner) noexcept;

// 公開でないリポジトリの名前 (owner/name と name) を、token 一致の登録語にする。
// id は "private-repo:" + SHA-256(小文字にした値) の先頭 12 桁。
[[nodiscard]] LeakExpected<std::vector<Keyword>> derive_private_repository_keywords(
    std::span<const Repository> repositories) noexcept;

struct MetadataFinding {
    std::string repository{}; // 登録語の値を伏せた owner/name
    std::string surface{};    // "metadata"
    std::string field{};      // "name" か "description"
    std::vector<std::string> keyword_ids{};
};

// 公開リポジトリの名前と説明に登録語が出ていないか調べる。
[[nodiscard]] LeakExpected<std::vector<MetadataFinding>> scan_public_repository_metadata(
    std::span<const Repository> repositories, std::span<const Keyword> keywords) noexcept;

// `git ls-files -z` で追跡ファイルの相対パスを得る。
[[nodiscard]] LeakExpected<std::vector<std::string>> list_tracked_files(
    std::string_view repository_path, const CommandRunner& command_runner = {}) noexcept;

// GitHub の remote URL (https / ssh) から "owner/name" を取り出す。GitHub でなければ nullopt。
[[nodiscard]] std::optional<std::string> parse_github_repository_name(std::string_view remote);

struct WorkspaceRepository {
    std::string name_with_owner{};
    std::string path{}; // checkout のディレクトリ (UTF-8)
};

// ワークスペースそのものと直下のディレクトリのうち、origin が GitHub を指す git リポジトリを返す。
// origin を読めないディレクトリは飛ばす。ワークスペースを読めないときは WorkspaceReadFailed。
[[nodiscard]] LeakExpected<std::vector<WorkspaceRepository>> list_workspace_repositories(
    std::string_view workspace_path, const CommandRunner& command_runner = {}) noexcept;

// repository を指すローカルの checkout をすべて返す (1 つとは限らない)。
// ディレクトリ名がリポジトリ名と一致するものを先に、それぞれパスの順 (locale_compare) に並べる。
[[nodiscard]] std::vector<WorkspaceRepository> select_workspace_repositories(
    const Repository& repository, std::span<const WorkspaceRepository> workspace_repositories);

} // namespace aiformat::leak
