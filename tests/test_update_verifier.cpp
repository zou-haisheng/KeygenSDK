#include <cassert>
#include <filesystem>
#include <fstream>
#include <string>

#include "KeygenSDK/UpdateVerifier.h"

namespace KeygenSDKTests {
namespace {

    std::filesystem::path writeTempFile(
        const std::string& name,
        const std::string& content) {

        const auto path =
            std::filesystem::current_path() / name;

        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out.write(
            content.data(),
            static_cast<std::streamsize>(content.size()));
        out.close();

        return path;
    }

    // RFC 8032 section 7.3, "TEST abc (ph)" — an independent Ed25519ph vector.
    constexpr const char* kRfcPublicKeyHex =
        "ec172b93ad5e563bf4932c70e1245034c35467ef2efd4d64ebf819683467e2bf";

    constexpr const char* kRfcSignatureB64 =
        "mKcCIvC4Ehqp0w+BPWg/gJ5GK0acf/h2OUmbuU5trkEx+FBCRjwqNVogA9BirfWqoQuMYeY2Biqq0RwqJgg0Bg";

} // namespace

    void testUpdateVerifierSha256() {
        const auto path =
            writeTempFile("keygensdk-test-sha256.bin", "abc");

        const auto digest =
            KeygenSDK::UpdateVerifier::sha256File(path);

        assert(
            digest ==
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");

        std::error_code ec;
        std::filesystem::remove(path, ec);
    }

    void testUpdateVerifierEd25519phAcceptsValidSignature() {
        const auto path =
            writeTempFile("keygensdk-test-sig.bin", "abc");

        KeygenSDK::ArtifactInfo artifact;
        artifact.signature = kRfcSignatureB64;

        const auto result =
            KeygenSDK::UpdateVerifier::verifyArtifact(
                path, artifact, kRfcPublicKeyHex);

        assert(result.ok);

        std::error_code ec;
        std::filesystem::remove(path, ec);
    }

    void testUpdateVerifierRejectsTamperedFile() {
        const auto path =
            writeTempFile("keygensdk-test-sig-tampered.bin", "abd");

        KeygenSDK::ArtifactInfo artifact;
        artifact.signature = kRfcSignatureB64;

        const auto result =
            KeygenSDK::UpdateVerifier::verifyArtifact(
                path, artifact, kRfcPublicKeyHex);

        assert(!result.ok);
        assert(result.error == KeygenSDK::ErrorCode::UpdateSignatureInvalid);

        std::error_code ec;
        std::filesystem::remove(path, ec);
    }

    void testUpdateVerifierRequiresPublicKey() {
        const auto path =
            writeTempFile("keygensdk-test-sig-nokey.bin", "abc");

        KeygenSDK::ArtifactInfo artifact;
        artifact.signature = kRfcSignatureB64;

        const auto result =
            KeygenSDK::UpdateVerifier::verifyArtifact(
                path, artifact, "");

        assert(!result.ok);
        assert(
            result.error ==
            KeygenSDK::ErrorCode::UpdateVerificationConfigError);

        std::error_code ec;
        std::filesystem::remove(path, ec);
    }

    void testUpdateVerifierChecksumMismatch() {
        const auto path =
            writeTempFile("keygensdk-test-checksum.bin", "abc");

        KeygenSDK::ArtifactInfo artifact;
        artifact.checksum = "AAAA";

        const auto result =
            KeygenSDK::UpdateVerifier::verifyArtifact(
                path, artifact, "");

        assert(!result.ok);
        assert(result.error == KeygenSDK::ErrorCode::UpdateIntegrityMismatch);

        std::error_code ec;
        std::filesystem::remove(path, ec);
    }

} // namespace KeygenSDKTests
