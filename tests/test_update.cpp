#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>

#include "KeygenSDK/HttpClient.h"
#include "KeygenSDK/UpdateClient.h"

namespace KeygenSDK {

    class UpdateClientTestAccess {
        public:
            static UpdateClient create(
                UpdateConfig config,
                IHttpClient& httpClient) {

                return UpdateClient(std::move(config), httpClient);
            }
    };

} // namespace KeygenSDK

namespace KeygenSDKTests {
namespace {

    class FakeHttpClient final : public KeygenSDK::IHttpClient {
        public:
            mutable std::string lastUrl;
            mutable KeygenSDK::HttpHeaders lastHeaders;
            int statusCode = 200;
            std::string responseBody;

            mutable std::string lastDownloadUrl;
            mutable KeygenSDK::HttpHeaders lastDownloadHeaders;
            std::string downloadContent;
            bool failDownload = false;
            bool failWrite = false;

            KeygenSDK::Result get(
                std::string_view url,
                KeygenSDK::HttpResponse& response) const override {

                lastUrl = std::string(url);
                lastHeaders.clear();
                response.statusCode = statusCode;
                response.body = responseBody;
                return KeygenSDK::Result::successResult();
            }

            KeygenSDK::Result get(
                std::string_view url,
                KeygenSDK::HttpResponse& response,
                const KeygenSDK::HttpHeaders& headers) const override {

                lastUrl = std::string(url);
                lastHeaders = headers;
                response.statusCode = statusCode;
                response.body = responseBody;
                return KeygenSDK::Result::successResult();
            }

            KeygenSDK::Result post(
                std::string_view url,
                std::string_view body,
                KeygenSDK::HttpResponse& response,
                const KeygenSDK::HttpHeaders& headers = {}) const override {

                (void)url;
                (void)body;
                (void)headers;
                response.statusCode = statusCode;
                response.body = responseBody;
                return KeygenSDK::Result::successResult();
            }

            KeygenSDK::Result deleteResource(
                std::string_view url,
                KeygenSDK::HttpResponse& response,
                const KeygenSDK::HttpHeaders& headers = {}) const override {

                (void)url;
                (void)headers;
                response.statusCode = statusCode;
                response.body = responseBody;
                return KeygenSDK::Result::successResult();
            }

            KeygenSDK::Result download(
                std::string_view url,
                const KeygenSDK::HttpHeaders& headers,
                const std::filesystem::path& destination,
                const KeygenSDK::DownloadProgressCallback& onProgress,
                const std::function<bool()>& shouldCancel) const override {

                lastDownloadUrl = std::string(url);
                lastDownloadHeaders = headers;

                if (failDownload) {
                    return KeygenSDK::Result::failure(
                        KeygenSDK::ErrorCode::NetworkError,
                        "mock download failed");
                }

                if (shouldCancel && shouldCancel()) {
                    return KeygenSDK::Result::failure(
                        KeygenSDK::ErrorCode::UpdateCancelled,
                        "mock download cancelled");
                }

                if (failWrite) {
                    return KeygenSDK::Result::failure(
                        KeygenSDK::ErrorCode::UpdateWriteFailed,
                        "mock write failed");
                }

                std::ofstream file(
                    destination, std::ios::binary | std::ios::trunc);
                if (!file.is_open()) {
                    return KeygenSDK::Result::failure(
                        KeygenSDK::ErrorCode::UpdateWriteFailed,
                        "mock download open failed");
                }
                file.write(
                    downloadContent.data(),
                    static_cast<std::streamsize>(downloadContent.size()));
                file.close();

                if (onProgress) {
                    onProgress({
                        downloadContent.size(),
                        downloadContent.size()
                    });
                }

                return KeygenSDK::Result::successResult();
            }
    };

    bool hasHeader(
        const KeygenSDK::HttpHeaders& headers,
        const std::string& prefix) {

        for (const auto& h : headers) {
            if (h.rfind(prefix, 0) == 0) {
                return true;
            }
        }
        return false;
    }

    KeygenSDK::UpdateConfig makeConfig() {
        KeygenSDK::UpdateConfig config;
        config.accountId = "test-account";
        config.currentVersion = "1.0.0";
        config.licenseKey = "TEST-KEY";
        return config;
    }

} // namespace

    void testUpdateCheckForUpdateFindsRelease() {
        FakeHttpClient http;
        http.statusCode = 200;
        http.responseBody = R"({
            "data": {
                "id": "release-id",
                "type": "releases",
                "attributes": {
                    "name": "App 2.0",
                    "description": "release notes",
                    "channel": "stable",
                    "status": "PUBLISHED",
                    "tag": "latest",
                    "version": "2.0.0"
                }
            },
            "included": [{
                "id": "artifact-id",
                "type": "artifacts",
                "attributes": {
                    "filename": "app-setup.exe",
                    "filetype": "exe",
                    "filesize": 12345,
                    "platform": "windows",
                    "arch": "x64",
                    "status": "UPLOADED"
                }
            }]
        })";

        auto client =
            KeygenSDK::UpdateClientTestAccess::create(
                makeConfig(),
                http);

        KeygenSDK::ReleaseInfo release;
        const auto result = client.checkForUpdate(release);

        assert(result.ok);
        assert(release.id == "release-id");
        assert(release.version == "2.0.0");
        assert(release.name == "App 2.0");
        assert(release.artifact.filename == "app-setup.exe");
        assert(release.artifact.arch == "x64");
        assert(release.artifact.filesize == 12345);

        assert(
            http.lastUrl.find(
                "/v1/accounts/test-account/releases/1.0.0/upgrade") !=
            std::string::npos);
        assert(http.lastUrl.find("channel=stable") != std::string::npos);
        assert(hasHeader(http.lastHeaders, "Authorization: License TEST-KEY"));
    }

    void testUpdateNoUpdateReturnsNoUpdateAvailable() {
        FakeHttpClient http;
        http.statusCode = 204;

        auto client =
            KeygenSDK::UpdateClientTestAccess::create(
                makeConfig(),
                http);

        KeygenSDK::ReleaseInfo release;
        const auto result = client.checkForUpdate(release);

        assert(!result.ok);
        assert(result.error == KeygenSDK::ErrorCode::NoUpdateAvailable);
    }

    void testUpdateNoUpdate404() {
        FakeHttpClient http;
        http.statusCode = 404;

        auto client =
            KeygenSDK::UpdateClientTestAccess::create(
                makeConfig(),
                http);

        KeygenSDK::ReleaseInfo release;
        const auto result = client.checkForUpdate(release);

        assert(!result.ok);
        assert(result.error == KeygenSDK::ErrorCode::NoUpdateAvailable);
    }

    void testUpdateServerError() {
        FakeHttpClient http;
        http.statusCode = 500;

        auto client =
            KeygenSDK::UpdateClientTestAccess::create(
                makeConfig(),
                http);

        KeygenSDK::ReleaseInfo release;
        const auto result = client.checkForUpdate(release);

        assert(!result.ok);
        assert(result.error == KeygenSDK::ErrorCode::ServerError);
    }

    void testUpdateInvalidJson() {
        FakeHttpClient http;
        http.statusCode = 200;
        http.responseBody = "not-json";

        auto client =
            KeygenSDK::UpdateClientTestAccess::create(
                makeConfig(),
                http);

        KeygenSDK::ReleaseInfo release;
        const auto result = client.checkForUpdate(release);

        assert(!result.ok);
        assert(result.error == KeygenSDK::ErrorCode::InvalidResponse);
    }

    void testUpdateMissingConfig() {
        FakeHttpClient http;

        KeygenSDK::UpdateConfig config;
        config.currentVersion = "1.0.0";

        auto client =
            KeygenSDK::UpdateClientTestAccess::create(
                config,
                http);

        KeygenSDK::ReleaseInfo release;
        const auto result = client.checkForUpdate(release);

        assert(!result.ok);
        assert(result.error == KeygenSDK::ErrorCode::InvalidConfiguration);
    }

    void testUpdatePicksMatchingArtifact() {
        FakeHttpClient http;
        http.statusCode = 200;
        http.responseBody = R"({
            "data": {
                "id": "release-id",
                "type": "releases",
                "attributes": {
                    "name": "App 2.0",
                    "channel": "stable",
                    "status": "PUBLISHED",
                    "tag": "latest",
                    "version": "2.0.0"
                }
            },
            "included": [
                {
                    "id": "mac-arm",
                    "type": "artifacts",
                    "attributes": {
                        "filename": "app-mac.dmg",
                        "filetype": "dmg",
                        "platform": "darwin",
                        "arch": "arm64",
                        "status": "UPLOADED"
                    }
                },
                {
                    "id": "win-x64",
                    "type": "artifacts",
                    "attributes": {
                        "filename": "app-win.exe",
                        "filetype": "exe",
                        "platform": "windows",
                        "arch": "amd64",
                        "status": "UPLOADED"
                    }
                }
            ]
        })";

        auto client =
            KeygenSDK::UpdateClientTestAccess::create(
                makeConfig(),
                http);

        KeygenSDK::ReleaseInfo release;
        const auto result = client.checkForUpdate(release);

        assert(result.ok);
        assert(release.artifact.id == "win-x64");
        assert(release.artifact.filename == "app-win.exe");
    }

    void testUpdateDownloadWritesFile() {
        FakeHttpClient http;
        http.downloadContent = "fake-artifact-bytes";

        KeygenSDK::ReleaseInfo release;
        release.artifact.id = "artifact-id";
        release.artifact.filename = "app.exe";

        auto client =
            KeygenSDK::UpdateClientTestAccess::create(
                makeConfig(),
                http);

        const auto dest =
            std::filesystem::current_path() /
            "keygensdk-test-update.bin";

        bool progressCalled = false;
        const auto result = client.downloadUpdate(
            release,
            dest,
            [&](const KeygenSDK::DownloadProgress& p) {
                progressCalled = true;
                assert(p.downloadedBytes == p.totalBytes);
            },
            nullptr);

        if (!result.ok) {
            std::fprintf(
                stderr,
                "downloadUpdate failed: code=%d msg=%s url=%s\n",
                static_cast<int>(result.error),
                result.message.c_str(),
                http.lastDownloadUrl.c_str());
        }
        assert(result.ok);
        assert(progressCalled);
        assert(
            http.lastDownloadUrl.find(
                "/v1/accounts/test-account/artifacts/artifact-id") !=
            std::string::npos);
        assert(
            hasHeader(
                http.lastDownloadHeaders,
                "Authorization: License TEST-KEY"));

        std::ifstream in(dest, std::ios::binary);
        const std::string content(
            (std::istreambuf_iterator<char>(in)),
            std::istreambuf_iterator<char>());
        assert(content == "fake-artifact-bytes");

        std::error_code ec;
        std::filesystem::remove(dest, ec);
    }

    void testUpdateDownloadMissingArtifact() {
        FakeHttpClient http;

        KeygenSDK::ReleaseInfo release;

        auto client =
            KeygenSDK::UpdateClientTestAccess::create(
                makeConfig(),
                http);

        const auto dest =
            std::filesystem::temp_directory_path() /
            "keygensdk-test-update-unused.bin";

        const auto result = client.downloadUpdate(release, dest);

        assert(!result.ok);
        assert(result.error == KeygenSDK::ErrorCode::InvalidConfiguration);
    }

    void testUpdateDownloadFailure() {
        FakeHttpClient http;
        http.failDownload = true;

        KeygenSDK::ReleaseInfo release;
        release.artifact.id = "artifact-id";

        auto client =
            KeygenSDK::UpdateClientTestAccess::create(
                makeConfig(),
                http);

        const auto dest =
            std::filesystem::temp_directory_path() /
            "keygensdk-test-update-unused.bin";

        const auto result = client.downloadUpdate(release, dest);

        assert(!result.ok);
        assert(result.error == KeygenSDK::ErrorCode::NetworkError);
    }

    void testUpdateDownloadCancelled() {
        FakeHttpClient http;
        http.downloadContent = "fake-artifact-bytes";

        KeygenSDK::ReleaseInfo release;
        release.artifact.id = "artifact-id";

        auto client =
            KeygenSDK::UpdateClientTestAccess::create(
                makeConfig(),
                http);

        const auto dest =
            std::filesystem::current_path() /
            "keygensdk-test-update-cancelled.bin";

        const std::function<bool()> shouldCancel =
            [] { return true; };
        const auto result = client.downloadUpdate(
            release, dest, {}, shouldCancel);

        assert(!result.ok);
        assert(result.error == KeygenSDK::ErrorCode::UpdateCancelled);
        assert(!std::filesystem::exists(dest));
    }

    void testUpdateDownloadWriteFailure() {
        FakeHttpClient http;
        http.failWrite = true;

        KeygenSDK::ReleaseInfo release;
        release.artifact.id = "artifact-id";

        auto client =
            KeygenSDK::UpdateClientTestAccess::create(
                makeConfig(),
                http);

        const auto dest =
            std::filesystem::current_path() /
            "keygensdk-test-update-unused.bin";

        const auto result = client.downloadUpdate(release, dest);

        assert(!result.ok);
        assert(result.error == KeygenSDK::ErrorCode::UpdateWriteFailed);
    }

} // namespace KeygenSDKTests
