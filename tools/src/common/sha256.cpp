#include "aiformat/common/sha256.h"

#include "aiformat/common/boundary.h"

#include <openssl/evp.h>

#include <array>
#include <cstddef>
#include <string>

namespace aiformat::common {

CommonExpected<std::string> sha256_hex(std::string_view data) noexcept {
    return guard_boundary(CommonError::Internal, [&]() -> CommonExpected<std::string> {
        std::array<unsigned char, EVP_MAX_MD_SIZE> digest{};
        unsigned int digest_size = 0;
        if (EVP_Digest(data.data(), data.size(), digest.data(), &digest_size, EVP_sha256(),
                       nullptr) != 1 ||
            digest_size != 32) {
            return make_failure(CommonError::DigestFailed);
        }
        constexpr char kHexDigits[] = "0123456789abcdef";
        std::string hex;
        hex.reserve(std::size_t{digest_size} * 2);
        for (std::size_t index = 0; index < digest_size; ++index) {
            const unsigned char byte = digest.at(index);
            hex.push_back(kHexDigits[byte >> 4U]);
            hex.push_back(kHexDigits[byte & 0x0FU]);
        }
        return hex;
    });
}

} // namespace aiformat::common
