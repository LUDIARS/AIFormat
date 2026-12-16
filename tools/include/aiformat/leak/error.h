#pragma once

#include "aiformat/common/error.h"

#include <cstdint>
#include <string_view>

namespace aiformat::leak {

// aiformat_leak の失敗の種類 (§C5.1)。文言は移行元の Node 版が throw していた Error の message
// と同じにしている。
enum class LeakError : std::uint8_t {
    InvalidKeywordConfig,       // 語ファイル・語の並びの形が正しくない
    CannotReadKeywordConfig,    // 語ファイルを読めない
    InvalidCategories,          // categories の宣言が正しくない
    InvalidWorkspaceRoots,      // workspaceRoots の宣言が正しくない
    InvalidGitLog,              // git log の出力を読めない
    InvalidRepositoryInventory, // gh の出力 (リポジトリの一覧) を読めない
    InvalidArgument,            // 呼び出しの引数が正しくない
    CommandStartFailed,         // git / gh を起動できない
    CommandTimedOut,            // git / gh が時間内に終わらない
    CommandFailed,       // git / gh が 0 以外で終わった、または異常終了した
    ScanFailed,          // strict な走査で、ファイルやディレクトリを読めない
    WorkspaceReadFailed, // ワークスペースのディレクトリを読めない
    Internal,            // 想定外の内部の失敗 (メモリ不足など)
};

[[nodiscard]] std::string_view to_string(LeakError error) noexcept;

// message に登録語の値を入れてはならない。入り得る文言 (外部コマンドの stderr など) は、
// レポートへ載せる前に redact_keyword_values を通す。
using LeakFailure = common::Failure<LeakError>;

template <class T>
using LeakExpected = common::Expected<T, LeakFailure>;

[[nodiscard]] common::Unexpected<LeakFailure> make_failure(LeakError code, std::string message);

} // namespace aiformat::leak
