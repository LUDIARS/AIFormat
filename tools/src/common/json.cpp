#include "aiformat/common/json.h"

#include "aiformat/common/boundary.h"
#include "aiformat/common/text.h"

#include <string>

namespace aiformat::common {

CommonExpected<Json> parse_json(std::string_view text) noexcept {
    return guard_boundary(CommonError::Internal, [&]() -> CommonExpected<Json> {
        // nlohmann は先頭の BOM を読み飛ばすが、JSON.parse は拒否する。Node 版と同じく拒否する。
        if (text.starts_with("\xEF\xBB\xBF")) {
            return make_failure(CommonError::InvalidJson,
                                "JSON must not start with a byte order mark.");
        }
        if (!is_well_formed_utf8(text)) {
            return make_failure(CommonError::InvalidJson, "JSON is not valid UTF-8.");
        }
        // allow_exceptions = false: 構文エラーは例外ではなく discarded で返る。
        Json parsed = Json::parse(text.begin(), text.end(), nullptr, false);
        if (parsed.is_discarded()) {
            return make_failure(CommonError::InvalidJson, "JSON syntax error.");
        }
        return parsed;
    });
}

CommonExpected<std::string> serialize_json(const Json& value, int indent) noexcept {
    return guard_boundary(CommonError::Internal, [&]() -> CommonExpected<std::string> {
        return value.dump(indent <= 0 ? -1 : indent, ' ', false, Json::error_handler_t::replace);
    });
}

} // namespace aiformat::common
