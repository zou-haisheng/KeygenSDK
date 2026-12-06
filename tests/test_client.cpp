#include <KeygenSDK/Client.h>
#include <KeygenSDK/HttpClient.h>
#include <KeygenSDK/MachineIdentity.h>
#include <KeygenSDK/LocalLicenseState.h>
#include <KeygenSDK/LocalLicenseStore.h>

#include <cassert>
#include <chrono>
#include <filesystem>
#include <string>
#include <utility>
#include <nlohmann/json.hpp>
#include <memory>
#include <vector>
#include <iostream>

#define RUN_TEST(fn) do { \
    std::cerr << "[ RUN ] " #fn << std::endl; \
    fn(); \
    std::cerr << "[ OK  ] " #fn << std::endl; \
} while (false)

namespace KeygenSDK {

    class ClientTestAccess {
        public:
            static Client create(
                Config config,
                IHttpClient& httpClient) {

                return Client(
                    std::move(config),
                    httpClient);
            }

            static Client create(
                Config config,
                IHttpClient& httpClient,
                std::unique_ptr<ILocalLicenseStore> localStore) {

                return Client(
                    std::move(config),
                    httpClient,
                    std::move(localStore));
            }
    };

} // namespace KeygenSDK

namespace KeygenSDKTests {

    void testLocalLicenseStoreSaveAndLoad();
    void testLocalLicenseStoreLoadMissingState();
    void testLocalLicenseStoreRemove();

    void testLocalLicenseSerializationRoundTrip();
    void testLocalLicenseSerializationRejectsInvalidState();
    void testLocalLicenseDeserializationRejectsMalformedJson();
    void testLocalLicenseDeserializationRejectsMissingVersion();
    void testLocalLicenseDeserializationRejectsUnsupportedVersion();
    void testLocalLicenseDeserializationRejectsMissingLicense();
    void testLocalLicenseDeserializationRejectsMissingMachine();
    void testLocalLicenseDeserializationRejectsMissingRequiredField();
    void testLocalLicenseDeserializationRejectsInvalidFieldType();
    void testLocalLicenseDeserializationRejectsEmptyRequiredField();
    void testLocalLicenseDeserializationAllowsUnknownFields();
    void testLocalLicenseSerializationPreservesMachineFile();
    void testLocalLicenseDeserializationAcceptsVersion1();

    void testFileLocalLicenseStoreSaveAndLoad();
    void testFileLocalLicenseStoreAtomicReplacement();
    void testFileLocalLicenseStoreDoesNotLeaveTemporaryFile();
    void testFileLocalLicenseStoreLoadMissingFile();
    void testFileLocalLicenseStoreRemove();
    void testFileLocalLicenseStoreMalformedJson();
    void testFileLocalLicenseStoreDoesNotStorePlaintext();
    void testFileLocalLicenseStoreRejectsTamperedData();

    void testLocalDataProtectionRoundTrip();
    void testLocalDataProtectionRejectsEmptyPlaintext();
    void testLocalDataProtectionRejectsEmptyProtectedData();
    void testLocalDataProtectionRejectsInvalidProtectedData();
    void testLocalDataProtectionDoesNotModifyOutputOnProtectFailure();
    void testLocalDataProtectionDoesNotModifyOutputOnUnprotectFailure();

    std::string makeMachineFileForClientTest(
        const std::string& payload,
        std::string& publicKeyHex);

    void testMachineFileVerifier();

    void testUpdateCheckForUpdateFindsRelease();
    void testUpdateNoUpdateReturnsNoUpdateAvailable();
    void testUpdateNoUpdate404();
    void testUpdateServerError();
    void testUpdateInvalidJson();
    void testUpdateMissingConfig();
    void testUpdatePicksMatchingArtifact();
    void testUpdateDownloadWritesFile();
    void testUpdateDownloadMissingArtifact();
    void testUpdateDownloadFailure();
    void testUpdateDownloadCancelled();
    void testUpdateDownloadWriteFailure();
    void testUpdateVerifierSha256();
    void testUpdateVerifierEd25519phAcceptsValidSignature();
    void testUpdateVerifierRejectsTamperedFile();
    void testUpdateVerifierRequiresPublicKey();
    void testUpdateVerifierChecksumMismatch();

#ifdef KEYGENSDK_TEST_C_API
    void testCApiCreateNullConfig();
    void testCApiCreateInvalidUtf8Path();
    void testCApiCreateChinesePath();
    void testCApiErrorCodeToString();
    void testCApiNullClientOperations();
    void testCApiMachineFingerprint();
    void testCApiExportMachineFileEmpty();
    void testCApiImportMachineFileWithoutState();
    void testCApiLicenseInfoEmpty();
    void testCApiRenewWithoutState();
    void testCApiUpdateClientCreateNullConfig();
    void testCApiUpdateClientCreateAndDestroy();
    void testCApiUpdateClientCheckForUpdateMissingConfig();
    void testCApiUpdateClientNullChecks();
#endif
}

namespace {

    class FakeHttpClient final : public KeygenSDK::IHttpClient {
        public:
            KeygenSDK::Result post(
                std::string_view url,
                std::string_view body,
                KeygenSDK::HttpResponse& response,
                const KeygenSDK::HttpHeaders& headers) const override {

                ++postCallCount;

                lastUrl = std::string(url);
                lastBody = std::string(body);
                lastHeaders = headers;

                postUrls.emplace_back(url);
                postBodies.emplace_back(body);
                postHeaders.push_back(headers);

                response.statusCode = statusCode;
                response.body = responseBody;

                if (postCallCount == 1 && !validationResponseBody.empty()) {
                    response.statusCode = validationStatusCode;
                    response.body = validationResponseBody;
                    return validationResult;
                }
                else if (postCallCount == 2 && !activationResponseBody.empty()) {
                    response.statusCode = activationStatusCode;
                    response.body = activationResponseBody;
                    return activationResult;
                }
                else if (postCallCount == 3 && !checkoutResponseBody.empty()) {
                    response.statusCode = checkoutStatusCode;
                    response.body = checkoutResponseBody;
                    return checkoutResult;
                }
                else {
                    response.statusCode = statusCode;
                    response.body = responseBody;
                    return result;
                }
            }

            KeygenSDK::Result get(
                std::string_view,
                KeygenSDK::HttpResponse&) const override {

                return KeygenSDK::Result::failure(
                    KeygenSDK::ErrorCode::Unknown,
                    "Fake GET is not implemented.");
            }

            KeygenSDK::Result deleteResource(
                std::string_view url,
                KeygenSDK::HttpResponse& response,
                const KeygenSDK::HttpHeaders& headers = {}) const override {

                lastDeleteUrl = std::string(url);
                lastDeleteHeaders = headers;
                ++deleteCallCount;

                response.statusCode = deleteStatusCode;
                response.body = deleteResponseBody;

                return deleteResult;
            }

            mutable std::string lastUrl;
            mutable std::string lastBody;
            mutable KeygenSDK::HttpHeaders lastHeaders;

            mutable std::vector<std::string> postUrls;
            mutable std::vector<std::string> postBodies;
            mutable std::vector<KeygenSDK::HttpHeaders> postHeaders;

            mutable int postCallCount{ 0 };
            mutable int deleteCallCount{ 0 };
            mutable std::string lastDeleteUrl;
            mutable KeygenSDK::HttpHeaders lastDeleteHeaders;

            long statusCode{ 200 };

            std::string responseBody;

            long validationStatusCode{ 200 };
            long activationStatusCode{ 201 };
            long checkoutStatusCode{ 200 };
            long deleteStatusCode{ 204 };

            std::string validationResponseBody;
            std::string activationResponseBody;
            std::string checkoutResponseBody;
            std::string deleteResponseBody;
        
            KeygenSDK::Result result =
                KeygenSDK::Result::successResult();

            KeygenSDK::Result validationResult =
                KeygenSDK::Result::successResult();

            KeygenSDK::Result activationResult =
                KeygenSDK::Result::successResult();

            KeygenSDK::Result checkoutResult =
                KeygenSDK::Result::successResult();

            KeygenSDK::Result deleteResult =
                KeygenSDK::Result::successResult();
    };

    KeygenSDK::Config testConfig() {
        return {
            .host = "https://example.invalid",
            .accountId = "test-account",
            .timeoutSeconds = 5,
        };
    }

    class FakeLocalLicenseStore final
        : public KeygenSDK::ILocalLicenseStore {

    public:
        KeygenSDK::Result load(
            KeygenSDK::LocalLicenseState& state) const override {

            ++loadCallCount;

            if (!loadResult.ok) {
                return loadResult;
            }

            state = storedState;
            return KeygenSDK::Result::successResult(
                "fake load");
        }

        KeygenSDK::Result save(
            const KeygenSDK::LocalLicenseState& state) override {

            ++saveCallCount;

            if (!saveResult.ok) {
                return saveResult;
            }

            storedState = state;

            return KeygenSDK::Result::successResult(
                "fake save");
        }

        KeygenSDK::Result remove() override {

            ++removeCallCount;

            if (!removeResult.ok) {
                return removeResult;
            }

            storedState = {};
            return KeygenSDK::Result::successResult(
                "fake remove");
        }

        mutable int loadCallCount{ 0 };
        int saveCallCount{ 0 };
        int removeCallCount{ 0 };

        mutable KeygenSDK::LocalLicenseState storedState;

        mutable KeygenSDK::Result loadResult =
            KeygenSDK::Result::successResult();

        KeygenSDK::Result saveResult =
            KeygenSDK::Result::successResult();

        KeygenSDK::Result removeResult =
            KeygenSDK::Result::successResult();
    };

    void testValidLicense() {
        FakeHttpClient http;

        http.responseBody = R"({
            "meta": {
                "valid": true,
                "code": "VALID"
            },
            "data": {
                "id": "test-license-id",
                "type": "licenses"
            }
        })";

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http);

        const auto result =
            client.validateOnline("TEST-LICENSE-KEY");

        assert(result.ok);
        assert(result.error == KeygenSDK::ErrorCode::None);

        assert(
            http.lastUrl ==
            "https://example.invalid/v1/accounts/test-account/licenses/actions/validate-key");

        const auto request =
            nlohmann::json::parse(http.lastBody);

        assert(request.contains("meta"));
        assert(request["meta"].is_object());
        assert(request["meta"]["key"] == "TEST-LICENSE-KEY");
        assert(request["meta"].contains("scope"));
        assert(request["meta"]["scope"].is_object());
        assert(request["meta"]["scope"]["fingerprint"].is_string());
        assert(
            !request["meta"]["scope"]["fingerprint"]
            .get<std::string>()
            .empty());
    }

    void testExpiredLicense() {
        FakeHttpClient http;

        http.responseBody = R"({
        "meta": {
            "valid": false,
            "code": "EXPIRED"
        }
    })";

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http);

        const auto result =
            client.validateOnline("TEST-LICENSE-KEY");

        assert(!result.ok);
        assert(
            result.error ==
            KeygenSDK::ErrorCode::LicenseExpired);
    }

    void testSuspendedLicense() {
        FakeHttpClient http;

        http.responseBody = R"({
        "meta": {
            "valid": false,
            "code": "SUSPENDED"
        }
    })";

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http);

        const auto result =
            client.validateOnline("TEST-LICENSE-KEY");

        assert(!result.ok);
        assert(
            result.error ==
            KeygenSDK::ErrorCode::LicenseSuspended);
    }

    void testOverdueLicense() {
        FakeHttpClient http;

        http.responseBody = R"({
        "meta": {
            "valid": false,
            "code": "OVERDUE"
        }
    })";

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http);

        const auto result =
            client.validateOnline("TEST-LICENSE-KEY");

        assert(!result.ok);
        assert(
            result.error ==
            KeygenSDK::ErrorCode::LicenseOverdue);
    }

    void testServerError() {
        FakeHttpClient http;

        http.statusCode = 500;
        http.responseBody = R"({
        "meta": {
            "valid": false,
            "code": "SERVER_ERROR"
        }
    })";

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http);

        const auto result =
            client.validateOnline("TEST-LICENSE-KEY");

        assert(!result.ok);
        assert(
            result.error ==
            KeygenSDK::ErrorCode::ServerError);
    }

    void testInvalidJson() {
        FakeHttpClient http;

        http.responseBody = "this is not valid json";

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http);

        const auto result =
            client.validateOnline("TEST-LICENSE-KEY");

        assert(!result.ok);
        assert(
            result.error ==
            KeygenSDK::ErrorCode::InvalidResponse);
    }

    void testMissingMeta() {
        FakeHttpClient http;

        http.responseBody = R"({
        "data": {}
    })";

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http);

        const auto result =
            client.validateOnline("TEST-LICENSE-KEY");

        assert(!result.ok);
        assert(
            result.error ==
            KeygenSDK::ErrorCode::InvalidResponse);
    }

    void testMissingValid() {
        FakeHttpClient http;

        http.responseBody = R"({
        "meta": {
            "code": "VALID"
        }
    })";

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http);

        const auto result =
            client.validateOnline("TEST-LICENSE-KEY");

        assert(!result.ok);
        assert(
            result.error ==
            KeygenSDK::ErrorCode::InvalidResponse);
    }

    void testMissingCode() {
        FakeHttpClient http;

        http.responseBody = R"({
        "meta": {
            "valid": true
        }
    })";

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http);

        const auto result =
            client.validateOnline("TEST-LICENSE-KEY");

        assert(!result.ok);
        assert(
            result.error ==
            KeygenSDK::ErrorCode::InvalidResponse);
    }

    void testMissingLicenseId() {
        FakeHttpClient http;

        http.responseBody = R"({
        "meta": {
            "valid": true,
            "code": "VALID"
        },
        "data": {
            "type": "licenses"
        }
    })";

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http);

        const auto result =
            client.validateOnline("TEST-LICENSE-KEY");

        assert(!result.ok);
        assert(
            result.error ==
            KeygenSDK::ErrorCode::InvalidResponse);
    }

    void testHttpClientFailure() {
        FakeHttpClient http;

        http.result = KeygenSDK::Result::failure(
            KeygenSDK::ErrorCode::NetworkError,
            "simulated network failure");

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http);

        const auto result =
            client.validateOnline("TEST-LICENSE-KEY");

        assert(!result.ok);
        assert(
            result.error ==
            KeygenSDK::ErrorCode::NetworkError);
    }

    void testHttp4xx() {
        FakeHttpClient http;

        http.statusCode = 400;
        http.responseBody = R"({
        "meta": {
            "valid": false,
            "code": "INVALID"
        }
    })";

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http);

        const auto result =
            client.validateOnline("TEST-LICENSE-KEY");

        assert(!result.ok);
    }
    void testKeygenErrorResponse() {
        FakeHttpClient http;

        http.statusCode = 404;

        http.responseBody = R"({
        "errors": [
            {
                "title": "Not Found",
                "detail": "The requested resource was not found.",
                "code": "NOT_FOUND"
            }
        ]
    })";

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http);

        const auto result =
            client.validateOnline("TEST-LICENSE-KEY");

        assert(!result.ok);
        assert(
            result.error ==
            KeygenSDK::ErrorCode::InvalidResponse);
    }

    void testInvalidHost() {
        KeygenSDK::Client client({
            .host = "http://example.invalid",
            .accountId = "test-account",
            .timeoutSeconds = 5,
            });

        const auto result =
            client.validateOnline("TEST-LICENSE-KEY");

        assert(!result.ok);
        assert(
            result.error ==
            KeygenSDK::ErrorCode::InvalidConfiguration);
    }

    void testEmptyHttpsHost() {
        KeygenSDK::Client client({
            .host = "https://",
            .accountId = "test-account",
            .timeoutSeconds = 5,
            });

        const auto result =
            client.validateOnline("TEST-LICENSE-KEY");

        assert(!result.ok);
        assert(
            result.error ==
            KeygenSDK::ErrorCode::InvalidConfiguration);
    }

    void testImportMachineFile() {
        FakeHttpClient http;

        http.validationResponseBody = R"({"meta":{"valid":true,"code":"VALID"},"data":{"id":"test-license-id","type":"licenses"}})";
        http.activationResponseBody = R"({"data":{"id":"test-machine-id","type":"machines","attributes":{"fingerprint":"test-fingerprint"}}})";
        http.checkoutResponseBody = R"({"data":{"type":"machine-files","attributes":{"certificate":"test-machine-file"}}})";

        auto store =
            std::make_unique<FakeLocalLicenseStore>();

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http,
                std::move(store));

        const auto activateResult =
            client.activate("TEST-LICENSE-KEY");

        assert(activateResult.ok);

        const auto importResult =
            client.importMachineFile("imported-machine-file");

        assert(importResult.ok);
        assert(client.exportMachineFile() == "imported-machine-file");
    }

    // Activation Success Test
    void testActivationSuccess() {
        FakeHttpClient http;

        http.validationResponseBody = R"({
            "meta": {
                "valid": true,
                "code": "VALID"
            },
            "data": {
                "id": "test-license-id",
                "type": "licenses"
            }
        })";

        http.activationResponseBody = R"({
        "data": {
            "id": "test-machine-id",
            "type": "machines",
            "attributes": {
                "fingerprint": "test-fingerprint"
            }
        }
    })";

        http.checkoutResponseBody = R"({
            "data": {
                "type": "machine-files",
                "attributes": {
                    "certificate": "test-machine-file"
                }
            }
        })";

        auto store =
            std::make_unique<FakeLocalLicenseStore>();

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http,
                std::move(store));
        const auto result =
            client.activate("TEST-LICENSE-KEY");

        assert(result.ok);
        assert(result.error == KeygenSDK::ErrorCode::None);

        assert(client.licenseId() == "test-license-id");
        assert(client.exportMachineFile() == "test-machine-file");
        assert(client.licenseExpiry().empty());

        assert(http.postCallCount == 3);

        assert(
            http.postUrls[1] ==
            "https://example.invalid/v1/accounts/test-account/machines");

        assert(
            http.postHeaders[1].size() == 1);

        assert(
            http.postHeaders[1][0] ==
            "Authorization: License TEST-LICENSE-KEY");

        const auto request =
            nlohmann::json::parse(http.postBodies[1]);

        assert(request.contains("data"));
        assert(request["data"].is_object());

        const auto& data = request["data"];

        assert(
            data["type"] == "machines");

        assert(
            data["attributes"].is_object());

        assert(
            data["attributes"]["fingerprint"].is_string());

        assert(
            !data["attributes"]["fingerprint"]
            .get<std::string>()
            .empty());

        assert(
            data["relationships"].is_object());

        assert(
            data["relationships"]["license"].is_object());

        const auto& license =
            data["relationships"]["license"]["data"];

        assert(
            license["type"] == "licenses");

        assert(
            license["id"] == "test-license-id");

        assert(
            http.postBodies[1].find("TEST-LICENSE-KEY") ==
            std::string::npos);

        assert(
            http.postUrls[2] ==
            "https://example.invalid/v1/accounts/test-account/machines/test-machine-id/actions/check-out?algorithm=aes-256-gcm%2Bed25519");

        assert(
            http.postHeaders[2].size() == 2);

        assert(
            http.postHeaders[2][0] ==
            "Authorization: License TEST-LICENSE-KEY");

        assert(
            http.postHeaders[2][1] ==
            "Accept: application/vnd.api+json");

        assert(http.postBodies[2].empty());
    }

    void testActivationStopsWhenLicenseIsInvalid() {
        FakeHttpClient http;

        http.validationResponseBody = R"({
        "meta": {
            "valid": false,
            "code": "INVALID"
        }
    })";

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http);

        const auto result =
            client.activate("TEST-LICENSE-KEY");

        assert(!result.ok);
        assert(
            result.error ==
            KeygenSDK::ErrorCode::InvalidLicense);

        // License validation failed, so machine creation must not happen.
        assert(http.postCallCount == 1);
    }

    void testActivationHttpFailure() {
        FakeHttpClient http;

        http.validationResponseBody = R"({
        "meta": {
            "valid": true,
            "code": "VALID"
        },
        "data": {
            "id": "test-license-id",
            "type": "licenses"
        }
    })";

        http.activationStatusCode = 422;
        http.activationResponseBody = R"({
        "errors": [
            {
                "code": "MACHINE_LIMIT_EXCEEDED"
            }
        ]
    })";

        auto client = KeygenSDK::ClientTestAccess::create(testConfig(), http);
        const auto result = client.activate("TEST-LICENSE-KEY");

        assert(!result.ok);
        assert(result.error == KeygenSDK::ErrorCode::ActivationFailed);
        assert(http.postCallCount == 2);
    }

    void testActivationServerError() {
        FakeHttpClient http;

        http.validationResponseBody = R"({
        "meta": {
            "valid": true,
            "code": "VALID"
        },
        "data": {
            "id": "test-license-id",
            "type": "licenses"
        }
    })";

        http.activationStatusCode = 500;
        http.activationResponseBody = R"({
        "errors": [
            {
                "code": "INTERNAL_ERROR"
            }
        ]
    })";

        auto client = KeygenSDK::ClientTestAccess::create(testConfig(), http);
        const auto result = client.activate("TEST-LICENSE-KEY");

        assert(!result.ok);
        assert(result.error == KeygenSDK::ErrorCode::ServerError);
        assert(http.postCallCount == 2);
    }

    void testActivationInvalidJson() {
        FakeHttpClient http;

        http.validationResponseBody = R"({
        "meta": {
            "valid": true,
            "code": "VALID"
        },
        "data": {
            "id": "test-license-id",
            "type": "licenses"
        }
    })";

        http.activationResponseBody = "not valid json";

        auto client = KeygenSDK::ClientTestAccess::create(testConfig(), http);
        const auto result = client.activate("TEST-LICENSE-KEY");

        assert(!result.ok);
        assert(result.error == KeygenSDK::ErrorCode::InvalidResponse);
        assert(http.postCallCount == 2);
    }

    void testActivationInvalidResponse() {
        FakeHttpClient http;

        http.validationResponseBody = R"({
        "meta": {
            "valid": true,
            "code": "VALID"
        },
        "data": {
            "id": "test-license-id",
            "type": "licenses"
        }
    })";

        http.activationResponseBody = R"({
        "data": {
            "type": "machines",
            "attributes": {
                "fingerprint": "test-fingerprint"
            }
        }
    })";

        auto client = KeygenSDK::ClientTestAccess::create(testConfig(), http);
        const auto result = client.activate("TEST-LICENSE-KEY");

        assert(!result.ok);
        assert(result.error == KeygenSDK::ErrorCode::InvalidResponse);
        assert(http.postCallCount == 2);
    }

    void testActivationInvalidType() {
        FakeHttpClient http;

        http.validationResponseBody = R"({
        "meta": {
            "valid": true,
            "code": "VALID"
        },
        "data": {
            "id": "test-license-id",
            "type": "licenses"
        }
    })";

        http.activationResponseBody = R"({
        "data": {
            "id": "test-machine-id",
            "type": "licenses",
            "attributes": {
                "fingerprint": "test-fingerprint"
            }
        }
    })";

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http);

        const auto result =
            client.activate("TEST-LICENSE-KEY");

        assert(!result.ok);
        assert(result.error ==
            KeygenSDK::ErrorCode::InvalidResponse);

        assert(http.postCallCount == 2);
    }

    void testActivationHttpClientFailure() {
        FakeHttpClient http;

        http.validationResponseBody = R"({
        "meta": {
            "valid": true,
            "code": "VALID"
        },
        "data": {
            "id": "test-license-id",
            "type": "licenses"
        }
    })";

        http.activationResponseBody = R"({
        "data": {
            "id": "test-machine-id",
            "type": "machines",
            "attributes": {
                "fingerprint": "test-fingerprint"
            }
        }
    })";

        http.activationResult =
            KeygenSDK::Result::failure(
                KeygenSDK::ErrorCode::NetworkError,
                "simulated activation network failure");

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http);

        const auto result =
            client.activate("TEST-LICENSE-KEY");

        assert(!result.ok);
        assert(result.error ==
            KeygenSDK::ErrorCode::NetworkError);
        assert(result.message ==
            "simulated activation network failure");

        assert(http.postCallCount == 2);
    }

    void testActivationMissingFingerprint() {
        FakeHttpClient http;

        http.validationResponseBody = R"({
        "meta": {
            "valid": true,
            "code": "VALID"
        },
        "data": {
            "id": "test-license-id",
            "type": "licenses"
        }
    })";

        http.activationResponseBody = R"({
        "data": {
            "id": "test-machine-id",
            "type": "machines",
            "attributes": {}
        }
    })";

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http);

        const auto result =
            client.activate("TEST-LICENSE-KEY");

        assert(!result.ok);
        assert(result.error ==
            KeygenSDK::ErrorCode::InvalidResponse);

        assert(http.postCallCount == 2);
    }

    void testActivationSetsLocalLicenseState() {
        FakeHttpClient http;

        auto store =
            std::make_unique<FakeLocalLicenseStore>();

        http.validationResponseBody = R"({
            "meta": {
                "valid": true,
                "code": "VALID"
            },
            "data": {
                "id": "test-license-id",
                "type": "licenses"
            }
        })";

        http.activationResponseBody = R"({
            "data": {
                "id": "test-machine-id",
                "type": "machines",
                "attributes": {
                    "fingerprint": "test-fingerprint"
                }
            }
        })";

        http.checkoutResponseBody = R"({
            "data": {
                "type": "machine-files",
                "attributes": {
                    "certificate": "test-machine-file"
                }
            }
        })";

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http,
                std::move(store));

        assert(!client.hasLocalLicense());

        const auto result =
            client.activate("TEST-LICENSE-KEY");

        assert(result.ok);
        assert(client.hasLocalLicense());
    }

    void testActivationFailureDoesNotSetLocalLicenseState() {
        FakeHttpClient http;

        http.validationResponseBody = R"({
        "meta": {
            "valid": true,
            "code": "VALID"
        },
        "data": {
            "id": "test-license-id",
            "type": "licenses"
        }
    })";

        http.activationResponseBody = R"({
        "errors": [
            {
                "title": "Machine Limit Exceeded",
                "code": "MACHINE_LIMIT_EXCEEDED"
            }
        ]
    })";

        http.activationStatusCode = 422;

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http);

        assert(!client.hasLocalLicense());

        const auto result =
            client.activate("TEST-LICENSE-KEY");

        assert(!result.ok);
        assert(result.error ==
            KeygenSDK::ErrorCode::ActivationFailed);

        assert(!client.hasLocalLicense());
        assert(http.postCallCount == 2);
    }

    void testDeactivateWithoutLocalLicense() {
        FakeHttpClient http;

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http);

        assert(!client.hasLocalLicense());

        const auto result =
            client.deactivate();

        assert(!result.ok);
        assert(
            result.error ==
            KeygenSDK::ErrorCode::InvalidLicense);

        assert(http.deleteCallCount == 0);
    }


    void testDeactivateHttpFailureKeepsLocalLicense() {
        FakeHttpClient http;

        auto store =
            std::make_unique<FakeLocalLicenseStore>();

        http.validationResponseBody = R"({
            "meta": {
                "valid": true,
                "code": "VALID"
            },
            "data": {
                "id": "test-license-id",
                "type": "licenses"
            }
        })";

        http.activationResponseBody = R"({
            "data": {
                "id": "test-machine-id",
                "type": "machines",
                "attributes": {
                    "fingerprint": "test-fingerprint"
                }
            }
        })";

        http.checkoutResponseBody = R"({
            "data": {
                "type": "machine-files",
                "attributes": {
                    "certificate": "test-machine-file"
                }
            }
        })";

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http,
                std::move(store));

        const auto activation =
            client.activate("TEST-LICENSE-KEY");

        assert(activation.ok);
        assert(client.hasLocalLicense());

        http.deleteResult =
            KeygenSDK::Result::failure(
                KeygenSDK::ErrorCode::NetworkError,
                "simulated delete network failure");

        const auto result =
            client.deactivate();

        assert(!result.ok);
        assert(
            result.error ==
            KeygenSDK::ErrorCode::NetworkError);

        assert(
            result.message ==
            "simulated delete network failure");

        assert(client.hasLocalLicense());
        assert(http.deleteCallCount == 1);

        assert(
            http.lastDeleteUrl ==
            "https://example.invalid/v1/accounts/test-account/machines/test-machine-id");

        assert(
            http.lastDeleteHeaders.size() == 1);

        assert(
            http.lastDeleteHeaders[0] ==
            "Authorization: License TEST-LICENSE-KEY");
    }


    void testDeactivateInvalidResponseKeepsLocalLicense() {
        FakeHttpClient http;

        auto store =
            std::make_unique<FakeLocalLicenseStore>();

        http.validationResponseBody = R"({
            "meta": {
                "valid": true,
                "code": "VALID"
            },
            "data": {
                "id": "test-license-id",
                "type": "licenses"
            }
        })";

        http.activationResponseBody = R"({
            "data": {
                "id": "test-machine-id",
                "type": "machines",
                "attributes": {
                    "fingerprint": "test-fingerprint"
                }
            }
        })";

        http.checkoutResponseBody = R"({
            "data": {
                "type": "machine-files",
                "attributes": {
                    "certificate": "test-machine-file"
                }
            }
        })";

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http,
                std::move(store));

        const auto activation =
            client.activate("TEST-LICENSE-KEY");

        assert(activation.ok);
        assert(client.hasLocalLicense());

        http.deleteStatusCode = 200;

        const auto result =
            client.deactivate();

        assert(!result.ok);
        assert(
            result.error ==
            KeygenSDK::ErrorCode::InvalidResponse);

        assert(client.hasLocalLicense());
        assert(http.deleteCallCount == 1);
    }


    void testDeactivateSuccessClearsLocalLicense() {
        FakeHttpClient http;

        auto store =
            std::make_unique<FakeLocalLicenseStore>();

        http.validationResponseBody = R"({
            "meta": {
                "valid": true,
                "code": "VALID"
            },
            "data": {
                "id": "test-license-id",
                "type": "licenses"
            }
        })";

        http.activationResponseBody = R"({
            "data": {
                "id": "test-machine-id",
                "type": "machines",
                "attributes": {
                    "fingerprint": "test-fingerprint"
                }
            }
        })";

        http.checkoutResponseBody = R"({
            "data": {
                "type": "machine-files",
                "attributes": {
                    "certificate": "test-machine-file"
                }
            }
        })";

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http,
                std::move(store));

        const auto activation =
            client.activate("TEST-LICENSE-KEY");

        assert(activation.ok);
        assert(client.hasLocalLicense());

        http.deleteStatusCode = 204;

        const auto result =
            client.deactivate();

        assert(result.ok);
        assert(
            result.error ==
            KeygenSDK::ErrorCode::None);

        assert(!client.hasLocalLicense());
        assert(http.deleteCallCount == 1);

        assert(
            http.lastDeleteUrl ==
            "https://example.invalid/v1/accounts/test-account/machines/test-machine-id");

        assert(
            http.lastDeleteHeaders.size() == 1);

        assert(
            http.lastDeleteHeaders[0] ==
            "Authorization: License TEST-LICENSE-KEY");
    }

    void testDeactivateRemovesLocalLicenseState() {
        FakeHttpClient http;

        http.validationResponseBody = R"({
            "meta": {
                "valid": true,
                "code": "VALID"
            },
            "data": {
                "id": "test-license-id",
                "type": "licenses"
            }
        })";

        http.activationResponseBody = R"({
            "data": {
                "id": "test-machine-id",
                "type": "machines",
                "attributes": {
                    "fingerprint": "test-fingerprint"
                }
            }
        })";

        http.checkoutResponseBody = R"({
            "data": {
                "type": "machine-files",
                "attributes": {
                    "certificate": "test-machine-file"
                }
            }
        })";

        auto store =
            std::make_unique<FakeLocalLicenseStore>();

        auto* storePtr = store.get();

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http,
                std::move(store));

        const auto activation =
            client.activate("TEST-LICENSE-KEY");

        assert(activation.ok);
        assert(client.hasLocalLicense());
        assert(storePtr->saveCallCount == 1);

        http.deleteStatusCode = 204;

        const auto result =
            client.deactivate();

        assert(result.ok);
        assert(result.error == KeygenSDK::ErrorCode::None);

        assert(storePtr->removeCallCount == 1);
        assert(!client.hasLocalLicense());
    }

    void testDeactivateFailsWhenLocalLicenseRemoveFails() {
        FakeHttpClient http;

        http.validationResponseBody = R"({
            "meta": {
                "valid": true,
                "code": "VALID"
            },
            "data": {
                "id": "test-license-id",
                "type": "licenses"
            }
        })";

        http.activationResponseBody = R"({
            "data": {
                "id": "test-machine-id",
                "type": "machines",
                "attributes": {
                    "fingerprint": "test-fingerprint"
                }
            }
        })";

        http.checkoutResponseBody = R"({
            "data": {
                "type": "machine-files",
                "attributes": {
                    "certificate": "test-machine-file"
                }
            }
        })";

        auto store =
            std::make_unique<FakeLocalLicenseStore>();

        store->removeResult =
            KeygenSDK::Result::failure(
                KeygenSDK::ErrorCode::LocalStorageError,
                "simulated local remove failure");

        auto* storePtr = store.get();

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http,
                std::move(store));

        const auto activation =
            client.activate("TEST-LICENSE-KEY");

        assert(activation.ok);
        assert(client.hasLocalLicense());

        http.deleteStatusCode = 204;

        const auto result =
            client.deactivate();

        assert(!result.ok);

        assert(
            result.error ==
            KeygenSDK::ErrorCode::LocalStorageError);

        assert(
            result.message ==
            "simulated local remove failure");

        assert(storePtr->removeCallCount == 1);

        // Remote machine has already been deleted.
        // Client must therefore no longer consider it active.
        assert(!client.hasLocalLicense());
    }

    void testLocalLicenseStateValid() {
        KeygenSDK::LocalLicenseState state{
            .licenseId = "test-license-id",
            .licenseKey = "TEST-LICENSE-KEY",
            .machineId = "test-machine-id",
            .machineFingerprint = "test-fingerprint"
        };

        assert(state.isValid());
    }

    void testLocalLicenseStateMissingLicenseId() {
        KeygenSDK::LocalLicenseState state{
            .licenseId = "",
            .licenseKey = "TEST-LICENSE-KEY",
            .machineId = "test-machine-id",
            .machineFingerprint = "test-fingerprint"
        };

        assert(!state.isValid());
    }

    void testLocalLicenseStateMissingLicenseKey() {
        KeygenSDK::LocalLicenseState state{
            .licenseId = "test-license-id",
            .licenseKey = "",
            .machineId = "test-machine-id",
            .machineFingerprint = "test-fingerprint"
        };

        assert(!state.isValid());
    }

    void testLocalLicenseStateMissingMachineId() {
        KeygenSDK::LocalLicenseState state{
            .licenseId = "test-license-id",
            .licenseKey = "TEST-LICENSE-KEY",
            .machineId = "",
            .machineFingerprint = "test-fingerprint"
        };

        assert(!state.isValid());
    }

    void testLocalLicenseStateMissingMachineFingerprint() {
        KeygenSDK::LocalLicenseState state{
            .licenseId = "test-license-id",
            .licenseKey = "TEST-LICENSE-KEY",
            .machineId = "test-machine-id",
            .machineFingerprint = ""
        };

        assert(!state.isValid());
    }

    void testMachineFingerprint() {
        std::string fingerprint;

        const auto result =
            KeygenSDK::MachineIdentity::fingerprint(fingerprint);

        assert(result.ok);
        assert(result.error == KeygenSDK::ErrorCode::None);

        assert(fingerprint.size() == 64);

        for (const char ch : fingerprint) {
            assert(
                (ch >= '0' && ch <= '9') ||
                (ch >= 'a' && ch <= 'f'));
        }
    }

    void testActivationSavesLocalLicenseState() {

        FakeHttpClient http;

        http.validationResponseBody = R"({
            "meta": {
                "valid": true,
                "code": "VALID"
            },
            "data": {
                "id": "test-license-id",
                "type": "licenses"
            }
        })";

        http.activationResponseBody = R"({
            "data": {
                "id": "test-machine-id",
                "type": "machines",
                "attributes": {
                    "fingerprint": "test-fingerprint"
                }
            }
        })";

        http.checkoutResponseBody = R"({
            "data": {
                "type": "machine-files",
                "attributes": {
                    "certificate": "test-machine-file"
                }
            }
        })";

        auto store =
            std::make_unique<FakeLocalLicenseStore>();

        auto* storePtr = store.get();

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http,
                std::move(store));

        const auto result =
            client.activate("TEST-LICENSE-KEY");

        assert(result.ok);

        assert(storePtr->saveCallCount == 1);

        assert(
            storePtr->storedState.licenseId ==
            "test-license-id");

        assert(
            storePtr->storedState.licenseKey ==
            "TEST-LICENSE-KEY");

        assert(
            storePtr->storedState.machineId ==
            "test-machine-id");

        assert(
            !storePtr->storedState.machineFingerprint.empty());

        assert(
            storePtr->storedState.machineFile ==
            "test-machine-file");

        assert(
            storePtr->storedState.isValid());

        assert(client.hasLocalLicense());
    }

    void testActivationFailsWhenLocalLicenseSaveFails() {

        FakeHttpClient http;

        http.validationResponseBody = R"({
            "meta": {
                "valid": true,
                "code": "VALID"
            },
            "data": {
                "id": "test-license-id",
                "type": "licenses"
            }
        })";

        http.activationResponseBody = R"({
            "data": {
                "id": "test-machine-id",
                "type": "machines",
                "attributes": {
                    "fingerprint": "test-fingerprint"
                }
            }
        })";

        http.checkoutResponseBody = R"({
            "data": {
                "type": "machine-files",
                "attributes": {
                    "certificate": "test-machine-file"
                }
            }
        })";

        auto store =
            std::make_unique<FakeLocalLicenseStore>();

        store->saveResult =
            KeygenSDK::Result::failure(
                KeygenSDK::ErrorCode::LocalStorageError,
                "simulated local save failure");

        auto* storePtr = store.get();

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http,
                std::move(store));

        const auto result =
            client.activate("TEST-LICENSE-KEY");

        assert(!result.ok);

        assert(
            result.error ==
            KeygenSDK::ErrorCode::LocalStorageError);

        assert(
            result.message ==
            "simulated local save failure");

        assert(storePtr->saveCallCount == 1);

        assert(!client.hasLocalLicense());
    }

    void testLoadLocalLicenseMissingState() {

        FakeHttpClient http;

        auto store =
            std::make_unique<FakeLocalLicenseStore>();

        store->loadResult =
            KeygenSDK::Result::failure(
                KeygenSDK::ErrorCode::LocalStateNotFound,
                "no local state");

        auto* storePtr = store.get();

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http,
                std::move(store));

        assert(!client.hasLocalLicense());

        const auto result =
            client.loadLocalLicense();

        assert(result.ok);

        assert(
            result.error ==
            KeygenSDK::ErrorCode::None);

        assert(!client.hasLocalLicense());

        assert(storePtr->loadCallCount == 1);
    }

    void testLoadLocalLicenseStorageFailure() {

        FakeHttpClient http;

        auto store =
            std::make_unique<FakeLocalLicenseStore>();

        store->loadResult =
            KeygenSDK::Result::failure(
                KeygenSDK::ErrorCode::LocalStorageError,
                "simulated local storage failure");

        auto* storePtr = store.get();

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http,
                std::move(store));

        const auto result =
            client.loadLocalLicense();

        assert(!result.ok);

        assert(
            result.error ==
            KeygenSDK::ErrorCode::LocalStorageError);

        assert(
            result.message ==
            "simulated local storage failure");

        assert(!client.hasLocalLicense());

        assert(storePtr->loadCallCount == 1);
    }

    void testLoadLocalLicenseSuccess() {
        FakeHttpClient http;
        auto store = std::make_unique<FakeLocalLicenseStore>();

        store->storedState = KeygenSDK::LocalLicenseState{
            .licenseId = "license-loaded",
            .licenseKey = "KEY-LOADED",
            .machineId = "machine-loaded",
            .machineFingerprint = "fingerprint-loaded"
        };

        auto* storePtr = store.get();

        KeygenSDK::Client client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http,
                std::move(store));

        const KeygenSDK::Result result = client.loadLocalLicense();

        assert(result.ok);
        assert(storePtr->loadCallCount == 1);
        assert(client.hasLocalLicense());
    }

    void testLoadLocalLicenseRejectsInvalidState() {
        FakeHttpClient http;
        auto store = std::make_unique<FakeLocalLicenseStore>();

        store->storedState = KeygenSDK::LocalLicenseState{};

        auto* storePtr = store.get();

        KeygenSDK::Client client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http,
                std::move(store));

        const KeygenSDK::Result result = client.loadLocalLicense();

        assert(!result.ok);
        assert(result.error == KeygenSDK::ErrorCode::LocalStorageError);
        assert(result.message ==
            "Local license state is invalid.");

        assert(storePtr->loadCallCount == 1);
        assert(!client.hasLocalLicense());
    }

    void testLoadLocalLicenseMissingStateClearsExistingState() {
        FakeHttpClient http;

        http.validationResponseBody = R"({
            "meta": {
                "valid": true,
                "code": "VALID"
            },
            "data": {
                "id": "test-license-id",
                "type": "licenses"
            }
        })";

        http.activationResponseBody = R"({
            "data": {
                "id": "test-machine-id",
                "type": "machines",
                "attributes": {
                    "fingerprint": "test-fingerprint"
                }
            }
        })";

        http.checkoutResponseBody = R"({
            "data": {
                "type": "machine-files",
                "attributes": {
                    "certificate": "test-machine-file"
                }
            }
        })";

        auto store =
            std::make_unique<FakeLocalLicenseStore>();

        auto* storePtr = store.get();

        KeygenSDK::Client client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http,
                std::move(store));

        const KeygenSDK::Result activateResult =
            client.activate("TEST-LICENSE-KEY");

        assert(activateResult.ok);
        assert(client.hasLocalLicense());

        storePtr->loadResult =
            KeygenSDK::Result::failure(
                KeygenSDK::ErrorCode::LocalStateNotFound,
                "Local license state not found.");

        const KeygenSDK::Result loadResult =
            client.loadLocalLicense();

        assert(loadResult.ok);
        assert(storePtr->loadCallCount == 1);
        assert(!client.hasLocalLicense());
    }

    void testClientDefaultLocalLicenseStoreLifecycle() {

        FakeHttpClient http;

        http.validationResponseBody = R"({
            "meta": {
                "valid": true,
                "code": "VALID"
            },
            "data": {
                "id": "test-license-id",
                "type": "licenses"
            }
        })";

        http.activationResponseBody = R"({
            "data": {
                "id": "test-machine-id",
                "type": "machines",
                "attributes": {
                    "fingerprint": "test-fingerprint"
                }
            }
        })";

        http.checkoutResponseBody = R"({
            "data": {
                "type": "machine-files",
                "attributes": {
                    "certificate": "test-machine-file"
                }
            }
        })";

        const auto testDirectory =
            std::filesystem::current_path() /
            "KeygenSDKTests" /
            ("ClientDefaultLocalLicenseStore-" +
             std::to_string(
                 std::chrono::system_clock::now()
                     .time_since_epoch()
                     .count()));

        std::error_code cleanupError;

        std::filesystem::remove_all(
            testDirectory,
            cleanupError);

        assert(!cleanupError);

        const auto licensePath =
            testDirectory /
            "license.dat";

        KeygenSDK::Config config = {
            .host = "https://example.invalid",
            .accountId = "test-account",
            .timeoutSeconds = 5,
            .localLicensePath = licensePath
        };

        {
            KeygenSDK::Client client =
                KeygenSDK::ClientTestAccess::create(
                    config,
                    http);

            const KeygenSDK::Result result =
                client.activate("TEST-LICENSE-KEY");

            assert(result.ok);
            assert(client.hasLocalLicense());

            assert(
                std::filesystem::exists(
                    licensePath));
        }

        {
            KeygenSDK::Client client =
                KeygenSDK::ClientTestAccess::create(
                    config,
                    http);

            assert(!client.hasLocalLicense());

            const KeygenSDK::Result result =
                client.loadLocalLicense();

            assert(result.ok);
            assert(client.hasLocalLicense());
        }

        {
            KeygenSDK::Client client =
                KeygenSDK::ClientTestAccess::create(
                    config,
                    http);

            const KeygenSDK::Result loadResult =
                client.loadLocalLicense();

            assert(loadResult.ok);
            assert(client.hasLocalLicense());

            http.deleteStatusCode = 204;

            const KeygenSDK::Result deactivateResult =
                client.deactivate();

            assert(deactivateResult.ok);
            assert(!client.hasLocalLicense());

            assert(
                !std::filesystem::exists(
                    licensePath));
        }

        std::filesystem::remove_all(
            testDirectory,
            cleanupError);
    }


    void testVerifyOfflineWithoutLocalLicense() {
        FakeHttpClient http;

        auto store =
            std::make_unique<FakeLocalLicenseStore>();

        store->loadResult =
            KeygenSDK::Result::failure(
                KeygenSDK::ErrorCode::LocalStateNotFound,
                "No local state.");

        auto* storePtr = store.get();

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http,
                std::move(store));

        const auto result = client.verifyOffline();

        assert(!result.ok);
        assert(
            result.error ==
            KeygenSDK::ErrorCode::OfflineDataMissing);

        assert(storePtr->loadCallCount == 1);
        assert(!client.hasLocalLicense());
        assert(http.postCallCount == 0);
    }

    void testVerifyOfflineWithoutMachineFile() {
        FakeHttpClient http;

        auto store =
            std::make_unique<FakeLocalLicenseStore>();

        store->storedState =
            KeygenSDK::LocalLicenseState{
                .licenseId = "test-license-id",
                .licenseKey = "TEST-LICENSE-KEY",
                .machineId = "test-machine-id",
                .machineFingerprint = "test-fingerprint",
                .machineFile = ""
        };

        auto* storePtr = store.get();

        auto client =
            KeygenSDK::ClientTestAccess::create(
                testConfig(),
                http,
                std::move(store));

        const auto loadResult = client.loadLocalLicense();

        assert(loadResult.ok);
        assert(client.hasLocalLicense());

        const auto result = client.verifyOffline();

        assert(!result.ok);
        assert(
            result.error ==
            KeygenSDK::ErrorCode::OfflineDataMissing);

        assert(storePtr->loadCallCount == 1);
        assert(http.postCallCount == 0);
    }

    void testVerifyOfflineRejectsInvalidMachineFile() {
        FakeHttpClient http;

        auto store =
            std::make_unique<FakeLocalLicenseStore>();

        store->storedState =
            KeygenSDK::LocalLicenseState{
                .licenseId = "test-license-id",
                .licenseKey = "TEST-LICENSE-KEY",
                .machineId = "test-machine-id",
                .machineFingerprint = "test-fingerprint",
                .machineFile = "not a machine file"
        };

        auto clientConfig = testConfig();
        clientConfig.accountPublicKey = std::string(64, '0');

        auto client =
            KeygenSDK::ClientTestAccess::create(
                clientConfig,
                http,
                std::move(store));

        const auto loadResult = client.loadLocalLicense();

        assert(loadResult.ok);
        assert(client.hasLocalLicense());

        const auto result = client.verifyOffline();

        assert(!result.ok);
        assert(
            result.error ==
            KeygenSDK::ErrorCode::OfflineVerificationFailed);
        assert(client.hasLocalLicense());
        assert(http.postCallCount == 0);
    }

    void testVerifyOfflineRejectsMachineIdMismatch() {
        FakeHttpClient http;

        const std::string payload =
            R"({"data":{"id":"machine-from-file","type":"machines","attributes":{"fingerprint":"TEST-MACHINE-FINGERPRINT"}},"meta":{"issued":"2020-01-01T00:00:00Z","expiry":"2999-01-01T00:00:00Z","ttl":3600}})";

        std::string publicKeyHex;
        const std::string machineFile =
            KeygenSDKTests::makeMachineFileForClientTest(
                payload,
                publicKeyHex);

        auto store =
            std::make_unique<FakeLocalLicenseStore>();

        store->storedState =
            KeygenSDK::LocalLicenseState{
                .licenseId = "test-license-id",
                .licenseKey = "TEST-MACHINE-FILE-LICENSE-KEY",
                .machineId = "machine-from-local-state",
                .machineFingerprint = "TEST-MACHINE-FINGERPRINT",
                .machineFile = machineFile
        };

        auto clientConfig = testConfig();
        clientConfig.accountPublicKey = publicKeyHex;

        auto client =
            KeygenSDK::ClientTestAccess::create(
                clientConfig,
                http,
                std::move(store));

        const auto loadResult = client.loadLocalLicense();

        assert(loadResult.ok);

        const auto result = client.verifyOffline();

        assert(!result.ok);
        assert(
            result.error ==
            KeygenSDK::ErrorCode::OfflineVerificationFailed);
        assert(http.postCallCount == 0);
    }

    void testVerifyOfflineAcceptsMatchingMachineId() {
        FakeHttpClient http;

        const std::string payload =
            R"({"data":{"id":"machine-for-local-state","type":"machines","attributes":{"fingerprint":"TEST-MACHINE-FINGERPRINT"}},"meta":{"issued":"2020-01-01T00:00:00Z","expiry":"2999-01-01T00:00:00Z","ttl":3600}})";

        std::string publicKeyHex;
        const std::string machineFile =
            KeygenSDKTests::makeMachineFileForClientTest(
                payload,
                publicKeyHex);

        auto store =
            std::make_unique<FakeLocalLicenseStore>();

        store->storedState =
            KeygenSDK::LocalLicenseState{
                .licenseId = "test-license-id",
                .licenseKey = "TEST-MACHINE-FILE-LICENSE-KEY",
                .machineId = "machine-for-local-state",
                .machineFingerprint = "TEST-MACHINE-FINGERPRINT",
                .machineFile = machineFile
        };

        auto clientConfig = testConfig();
        clientConfig.accountPublicKey = publicKeyHex;

        auto client =
            KeygenSDK::ClientTestAccess::create(
                clientConfig,
                http,
                std::move(store));

        const auto loadResult = client.loadLocalLicense();

        assert(loadResult.ok);
        assert(client.hasLocalLicense());

        const auto result = client.verifyOffline();

        assert(result.ok);
        assert(result.error == KeygenSDK::ErrorCode::None);
        assert(http.postCallCount == 0);

        assert(client.licenseId() == "test-license-id");
        assert(client.machineFileExpiry() == "2999-01-01T00:00:00Z");
    }

    void testVerifyOfflineRejectsExpiredMachineFile() {
        FakeHttpClient http;

        const std::string payload =
            R"({"data":{"id":"machine-for-local-state","type":"machines","attributes":{"fingerprint":"TEST-MACHINE-FINGERPRINT"}},"meta":{"issued":"1999-12-31T23:00:00Z","expiry":"2000-01-01T00:00:00Z","ttl":3600}})";

        std::string publicKeyHex;
        const std::string machineFile =
            KeygenSDKTests::makeMachineFileForClientTest(
                payload,
                publicKeyHex);

        auto store =
            std::make_unique<FakeLocalLicenseStore>();

        store->storedState =
            KeygenSDK::LocalLicenseState{
                .licenseId = "test-license-id",
                .licenseKey = "TEST-MACHINE-FILE-LICENSE-KEY",
                .machineId = "machine-for-local-state",
                .machineFingerprint = "TEST-MACHINE-FINGERPRINT",
                .machineFile = machineFile
        };

        auto clientConfig = testConfig();
        clientConfig.accountPublicKey = publicKeyHex;

        auto client =
            KeygenSDK::ClientTestAccess::create(
                clientConfig,
                http,
                std::move(store));

        const auto loadResult = client.loadLocalLicense();

        assert(loadResult.ok);

        const auto result = client.verifyOffline();

        assert(!result.ok);
        assert(result.error == KeygenSDK::ErrorCode::LicenseExpired);
        assert(http.postCallCount == 0);
    }

} // namespace

int main() {
    using namespace KeygenSDK;

    static_assert(
        toString(ErrorCode::NetworkError) ==
        "network_error");

    const Result success =
        Result::successResult("ok");

    assert(success.ok);
    assert(success.success());
    assert(success.error == ErrorCode::None);

    const Result failure =
        Result::failure(
            ErrorCode::InvalidLicense,
            "bad key");

    assert(!failure.ok);
    assert(
        failure.error ==
        ErrorCode::InvalidLicense);

    assert(failure.message == "bad key");

    Client client({
        .host = "https://example.invalid",
        .accountId = "account",
        });

    const Result emptyKey =
        client.validateOnline("");

    assert(!emptyKey.ok);
    assert(
        emptyKey.error ==
        ErrorCode::InvalidLicense);

    assert(!client.hasLocalLicense());

    RUN_TEST(testValidLicense);
    RUN_TEST(testExpiredLicense);
    RUN_TEST(testSuspendedLicense);
    RUN_TEST(testOverdueLicense);
    RUN_TEST(testServerError);
    RUN_TEST(testInvalidJson);
    RUN_TEST(testMissingMeta);
    RUN_TEST(testMissingValid);
    RUN_TEST(testMissingCode);
    RUN_TEST(testMissingLicenseId);
    RUN_TEST(testHttpClientFailure);
    RUN_TEST(testHttp4xx);
    RUN_TEST(testKeygenErrorResponse);
    RUN_TEST(testInvalidHost);
    RUN_TEST(testEmptyHttpsHost);
    RUN_TEST(testMachineFingerprint);
    RUN_TEST(testLocalLicenseStateValid);
    RUN_TEST(testLocalLicenseStateMissingLicenseId);
    RUN_TEST(testLocalLicenseStateMissingLicenseKey);
    RUN_TEST(testLocalLicenseStateMissingMachineId);
    RUN_TEST(testLocalLicenseStateMissingMachineFingerprint);
    RUN_TEST(testImportMachineFile);
    RUN_TEST(testActivationSuccess);
    RUN_TEST(testActivationSavesLocalLicenseState);
    RUN_TEST(testActivationFailsWhenLocalLicenseSaveFails);
    RUN_TEST(testActivationStopsWhenLicenseIsInvalid);
    RUN_TEST(testActivationHttpFailure);
    RUN_TEST(testActivationServerError);
    RUN_TEST(testActivationInvalidJson);
    RUN_TEST(testActivationInvalidResponse);
    RUN_TEST(testActivationInvalidType);
    RUN_TEST(testActivationHttpClientFailure);
    RUN_TEST(testActivationMissingFingerprint);
    RUN_TEST(testActivationSetsLocalLicenseState);
    RUN_TEST(testActivationFailureDoesNotSetLocalLicenseState);
    RUN_TEST(testDeactivateWithoutLocalLicense);
    RUN_TEST(testDeactivateHttpFailureKeepsLocalLicense);
    RUN_TEST(testDeactivateInvalidResponseKeepsLocalLicense);
    RUN_TEST(testDeactivateSuccessClearsLocalLicense);
    RUN_TEST(testDeactivateRemovesLocalLicenseState);
    RUN_TEST(testDeactivateFailsWhenLocalLicenseRemoveFails);
    RUN_TEST(testLoadLocalLicenseMissingState);
    RUN_TEST(testLoadLocalLicenseStorageFailure);
    RUN_TEST(testLoadLocalLicenseSuccess);
    RUN_TEST(testLoadLocalLicenseRejectsInvalidState);
    RUN_TEST(testLoadLocalLicenseMissingStateClearsExistingState);
    RUN_TEST(testClientDefaultLocalLicenseStoreLifecycle);

    RUN_TEST(testVerifyOfflineWithoutLocalLicense);
    RUN_TEST(testVerifyOfflineWithoutMachineFile);
    RUN_TEST(testVerifyOfflineRejectsInvalidMachineFile);
    RUN_TEST(testVerifyOfflineRejectsMachineIdMismatch);
    RUN_TEST(testVerifyOfflineAcceptsMatchingMachineId);
    RUN_TEST(testVerifyOfflineRejectsExpiredMachineFile);

    RUN_TEST(KeygenSDKTests::testLocalLicenseStoreSaveAndLoad);
    RUN_TEST(KeygenSDKTests::testLocalLicenseStoreLoadMissingState);
    RUN_TEST(KeygenSDKTests::testLocalLicenseStoreRemove);

    RUN_TEST(KeygenSDKTests::testLocalLicenseSerializationRoundTrip);
    RUN_TEST(KeygenSDKTests::testLocalLicenseSerializationRejectsInvalidState);
    RUN_TEST(KeygenSDKTests::testLocalLicenseDeserializationRejectsMalformedJson);
    RUN_TEST(KeygenSDKTests::testLocalLicenseDeserializationRejectsMissingVersion);
    RUN_TEST(KeygenSDKTests::testLocalLicenseDeserializationRejectsUnsupportedVersion);
    RUN_TEST(KeygenSDKTests::testLocalLicenseDeserializationRejectsMissingLicense);
    RUN_TEST(KeygenSDKTests::testLocalLicenseDeserializationRejectsMissingMachine);
    RUN_TEST(KeygenSDKTests::testLocalLicenseDeserializationRejectsMissingRequiredField);
    RUN_TEST(KeygenSDKTests::testLocalLicenseDeserializationRejectsInvalidFieldType);
    RUN_TEST(KeygenSDKTests::testLocalLicenseDeserializationRejectsEmptyRequiredField);
    RUN_TEST(KeygenSDKTests::testLocalLicenseDeserializationAllowsUnknownFields);
    RUN_TEST(KeygenSDKTests::testLocalLicenseSerializationPreservesMachineFile);
    RUN_TEST(KeygenSDKTests::testLocalLicenseDeserializationAcceptsVersion1);

    RUN_TEST(KeygenSDKTests::testFileLocalLicenseStoreSaveAndLoad);
    RUN_TEST(KeygenSDKTests::testFileLocalLicenseStoreAtomicReplacement);
    RUN_TEST(KeygenSDKTests::testFileLocalLicenseStoreDoesNotLeaveTemporaryFile);
    RUN_TEST(KeygenSDKTests::testFileLocalLicenseStoreLoadMissingFile);
    RUN_TEST(KeygenSDKTests::testFileLocalLicenseStoreRemove);
    RUN_TEST(KeygenSDKTests::testFileLocalLicenseStoreMalformedJson);
    RUN_TEST(KeygenSDKTests::testFileLocalLicenseStoreDoesNotStorePlaintext);
    RUN_TEST(KeygenSDKTests::testFileLocalLicenseStoreRejectsTamperedData);

    RUN_TEST(KeygenSDKTests::testLocalDataProtectionRoundTrip);
    RUN_TEST(KeygenSDKTests::testLocalDataProtectionRejectsEmptyPlaintext);
    RUN_TEST(KeygenSDKTests::testLocalDataProtectionRejectsEmptyProtectedData);
    RUN_TEST(KeygenSDKTests::testLocalDataProtectionRejectsInvalidProtectedData);
    RUN_TEST(KeygenSDKTests::testLocalDataProtectionDoesNotModifyOutputOnProtectFailure);
    RUN_TEST(KeygenSDKTests::testLocalDataProtectionDoesNotModifyOutputOnUnprotectFailure);
    
    RUN_TEST(KeygenSDKTests::testMachineFileVerifier);

    RUN_TEST(KeygenSDKTests::testUpdateCheckForUpdateFindsRelease);
    RUN_TEST(KeygenSDKTests::testUpdateNoUpdateReturnsNoUpdateAvailable);
    RUN_TEST(KeygenSDKTests::testUpdateNoUpdate404);
    RUN_TEST(KeygenSDKTests::testUpdateServerError);
    RUN_TEST(KeygenSDKTests::testUpdateInvalidJson);
    RUN_TEST(KeygenSDKTests::testUpdateMissingConfig);
    RUN_TEST(KeygenSDKTests::testUpdatePicksMatchingArtifact);
    RUN_TEST(KeygenSDKTests::testUpdateDownloadWritesFile);
    RUN_TEST(KeygenSDKTests::testUpdateDownloadMissingArtifact);
    RUN_TEST(KeygenSDKTests::testUpdateDownloadFailure);
    RUN_TEST(KeygenSDKTests::testUpdateDownloadCancelled);
    RUN_TEST(KeygenSDKTests::testUpdateDownloadWriteFailure);
    RUN_TEST(KeygenSDKTests::testUpdateVerifierSha256);
    RUN_TEST(KeygenSDKTests::testUpdateVerifierEd25519phAcceptsValidSignature);
    RUN_TEST(KeygenSDKTests::testUpdateVerifierRejectsTamperedFile);
    RUN_TEST(KeygenSDKTests::testUpdateVerifierRequiresPublicKey);
    RUN_TEST(KeygenSDKTests::testUpdateVerifierChecksumMismatch);

#ifdef KEYGENSDK_TEST_C_API
    RUN_TEST(KeygenSDKTests::testCApiCreateNullConfig);
    RUN_TEST(KeygenSDKTests::testCApiCreateInvalidUtf8Path);
    RUN_TEST(KeygenSDKTests::testCApiCreateChinesePath);
    RUN_TEST(KeygenSDKTests::testCApiErrorCodeToString);
    RUN_TEST(KeygenSDKTests::testCApiNullClientOperations);
    RUN_TEST(KeygenSDKTests::testCApiMachineFingerprint);
    RUN_TEST(KeygenSDKTests::testCApiExportMachineFileEmpty);
    RUN_TEST(KeygenSDKTests::testCApiImportMachineFileWithoutState);
    RUN_TEST(KeygenSDKTests::testCApiLicenseInfoEmpty);
    RUN_TEST(KeygenSDKTests::testCApiRenewWithoutState);
    RUN_TEST(KeygenSDKTests::testCApiUpdateClientCreateNullConfig);
    RUN_TEST(KeygenSDKTests::testCApiUpdateClientCreateAndDestroy);
    RUN_TEST(KeygenSDKTests::testCApiUpdateClientCheckForUpdateMissingConfig);
    RUN_TEST(KeygenSDKTests::testCApiUpdateClientNullChecks);
#endif

    return 0;
}