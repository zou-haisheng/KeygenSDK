#include "KeygenSDK/WinHttpClient.h"

#include <windows.h>
#include <winhttp.h>

#include <cstdlib>
#include <string>

namespace KeygenSDK {
namespace {

    bool splitUrl(std::string_view url, std::wstring& host, WORD& port, std::wstring& path) {
        if (url.rfind("https://", 0) != 0) {
            return false;
        }

        std::string_view rest = url.substr(8);
        const size_t slash = rest.find('/');
        std::string_view authority = rest.substr(0, slash);
        path = slash == std::string_view::npos
            ? L"/"
            : std::wstring(rest.substr(slash).begin(), rest.substr(slash).end());

        const size_t colon = authority.rfind(':');
        if (colon != std::string_view::npos) {
            host.assign(authority.substr(0, colon).begin(), authority.substr(0, colon).end());
            port = static_cast<WORD>(std::strtoul(
                std::string(authority.substr(colon + 1)).c_str(), nullptr, 10));
        } else {
            host.assign(authority.begin(), authority.end());
            port = 443;
        }

        return !host.empty();
    }

    std::wstring utf8ToWide(std::string_view u) {
        if (u.empty()) {
            return {};
        }
        const int n = MultiByteToWideChar(CP_UTF8, 0, u.data(), static_cast<int>(u.size()), nullptr, 0);
        if (n <= 0) {
            return {};
        }
        std::wstring w(static_cast<size_t>(n), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, u.data(), static_cast<int>(u.size()), w.data(), n);
        return w;
    }

} // namespace

class WinHttpClient::Impl {
public:
    explicit Impl(long timeoutSeconds)
        : timeoutMs_(timeoutSeconds > 0 ? timeoutSeconds * 1000 : 15000) {
        session_ = WinHttpOpen(
            L"KeygenSDK/1.1",
            WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
            WINHTTP_NO_PROXY_NAME,
            WINHTTP_NO_PROXY_BYPASS,
            0);
    }

    ~Impl() {
        if (session_) {
            WinHttpCloseHandle(session_);
        }
    }

    Result perform(
        const char* method,
        std::string_view url,
        std::string_view body,
        bool hasBody,
        const HttpHeaders& headers,
        HttpResponse& response) const {

        if (!session_) {
            return Result::failure(ErrorCode::NetworkError, "WinHttpOpen failed.");
        }

        std::wstring host;
        WORD port = 443;
        std::wstring path;
        if (!splitUrl(url, host, port, path)) {
            return Result::failure(ErrorCode::InvalidConfiguration, "URL must be HTTPS.");
        }

        const HINTERNET connect = WinHttpConnect(session_, host.c_str(), port, 0);
        if (!connect) {
            return Result::failure(ErrorCode::NetworkError, "WinHttpConnect failed.");
        }

        const HINTERNET request = WinHttpOpenRequest(
            connect,
            utf8ToWide(method).c_str(),
            path.c_str(),
            nullptr,
            WINHTTP_NO_REFERER,
            WINHTTP_DEFAULT_ACCEPT_TYPES,
            WINHTTP_FLAG_SECURE);

        if (!request) {
            WinHttpCloseHandle(connect);
            return Result::failure(ErrorCode::NetworkError, "WinHttpOpenRequest failed.");
        }

        WinHttpSetTimeouts(request, timeoutMs_, timeoutMs_, timeoutMs_, timeoutMs_);

        std::string headerBlock;
        for (const auto& h : headers) {
            headerBlock += h;
            headerBlock += "\r\n";
        }
        const std::wstring headersWide = utf8ToWide(headerBlock);

        const BOOL sent = WinHttpSendRequest(
            request,
            headersWide.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : headersWide.c_str(),
            headersWide.empty() ? 0 : static_cast<DWORD>(-1),
            (hasBody && !body.empty()) ? const_cast<char*>(body.data()) : WINHTTP_NO_REQUEST_DATA,
            hasBody ? static_cast<DWORD>(body.size()) : 0,
            hasBody ? static_cast<DWORD>(body.size()) : 0,
            0);

        if (!sent) {
            WinHttpCloseHandle(request);
            WinHttpCloseHandle(connect);
            return Result::failure(ErrorCode::NetworkError, "WinHttpSendRequest failed.");
        }

        if (!WinHttpReceiveResponse(request, nullptr)) {
            WinHttpCloseHandle(request);
            WinHttpCloseHandle(connect);
            return Result::failure(ErrorCode::NetworkError, "WinHttpReceiveResponse failed.");
        }

        DWORD status = 0;
        DWORD statusSize = sizeof(status);
        WinHttpQueryHeaders(
            request,
            WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX,
            &status,
            &statusSize,
            WINHTTP_NO_HEADER_INDEX);

        response = {};
        response.statusCode = static_cast<long>(status);

        std::string bodyText;
        char buffer[4096];
        DWORD read = 0;
        while (WinHttpReadData(request, buffer, sizeof(buffer), &read) && read > 0) {
            bodyText.append(buffer, read);
        }
        response.body = std::move(bodyText);

        WinHttpCloseHandle(request);
        WinHttpCloseHandle(connect);
        return Result::successResult();
    }

private:
    HINTERNET session_ = nullptr;
    DWORD timeoutMs_ = 15000;
};

WinHttpClient::WinHttpClient(long timeoutSeconds)
    : impl_(new Impl(timeoutSeconds)) {}

WinHttpClient::~WinHttpClient() {
    delete impl_;
}

Result WinHttpClient::get(std::string_view url, HttpResponse& response) const {
    return impl_->perform("GET", url, {}, false, {}, response);
}

Result WinHttpClient::get(
    std::string_view url,
    HttpResponse& response,
    const HttpHeaders& headers) const {

    return impl_->perform("GET", url, {}, false, headers, response);
}

Result WinHttpClient::post(
    std::string_view url,
    std::string_view body,
    HttpResponse& response,
    const HttpHeaders& headers) const {

    HttpHeaders all;
    all.emplace_back("Content-Type: application/vnd.api+json");
    all.emplace_back("Accept: application/vnd.api+json");
    for (const auto& h : headers) {
        all.emplace_back(h);
    }
    return impl_->perform("POST", url, body, true, all, response);
}

Result WinHttpClient::deleteResource(
    std::string_view url,
    HttpResponse& response,
    const HttpHeaders& headers) const {

    HttpHeaders all;
    all.emplace_back("Content-Type: application/vnd.api+json");
    all.emplace_back("Accept: application/vnd.api+json");
    for (const auto& h : headers) {
        all.emplace_back(h);
    }
    return impl_->perform("DELETE", url, {}, false, all, response);
}

} // namespace KeygenSDK
