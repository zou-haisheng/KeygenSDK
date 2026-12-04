#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "KeygenSDK/Error.h"

namespace KeygenSDK {
    using HttpHeaders = std::vector<std::string>;

    struct HttpResponse {
        long statusCode{ 0 };
        std::string body;
    };

    class IHttpClient {
        public:
            virtual ~IHttpClient() = default;

            [[nodiscard]] virtual Result get(
                std::string_view url,
                HttpResponse& response) const = 0;

            // GET with custom headers. Default impl only supports the header-less case;
            // implementations that can send headers override this.
            [[nodiscard]] virtual Result get(
                std::string_view url,
                HttpResponse& response,
                const HttpHeaders& headers) const {

                if (headers.empty()) {
                    return get(url, response);
                }
                return Result::failure(
                    ErrorCode::InvalidConfiguration,
                    "This HTTP client does not support GET with headers.");
            }

            [[nodiscard]] virtual Result post(
                std::string_view url,
                std::string_view body,
                HttpResponse& response,
                const HttpHeaders& headers = {}) const = 0;

            [[nodiscard]] virtual Result deleteResource(
                std::string_view url,
                HttpResponse& response,
                const HttpHeaders& headers = {}) const = 0;
    };
} // namespace KeygenSDK
