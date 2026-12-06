#include <KeygenSDK/UpdateClient.h>

#include <cstdio>
#include <filesystem>
#include <string>

int main() {
    KeygenSDK::UpdateConfig config;
    config.accountId = "YOUR_ACCOUNT_ID";
    config.productId = "YOUR_PRODUCT_ID";
    config.currentVersion = "1.0.0";
    config.channel = "stable";
    config.licenseKey = "YOUR_LICENSE_KEY";           // optional for OPEN distribution
    config.publicKey = "YOUR_ED25519_PUBLIC_KEY_HEX"; // for signature verification

    KeygenSDK::UpdateClient client(std::move(config));

    // 1. Check for the latest upgrade.
    KeygenSDK::ReleaseInfo release;
    const auto check = client.checkForUpdate(release);

    if (!check.ok) {
        if (check.error == KeygenSDK::ErrorCode::NoUpdateAvailable) {
            std::printf("Already up to date.\n");
            return 0;
        }
        std::printf("Update check failed: %s\n", check.message.c_str());
        return 1;
    }

    std::printf("Update available: %s\n", release.version.c_str());

    // 2. Download the artifact (streams to disk, atomic replace).
    const std::filesystem::path destination = "update.pkg";
    const auto download = client.downloadUpdate(release, destination);

    if (!download.ok) {
        std::printf("Download failed: %s\n", download.message.c_str());
        return 1;
    }

    // 3. Verify integrity (SHA-512 checksum) and authenticity (Ed25519ph).
    const auto verified = client.verifyArtifact(destination, release);

    if (!verified.ok) {
        std::printf("Verification failed: %s\n", verified.message.c_str());
        return 1;
    }

    std::printf(
        "Downloaded and verified %s -> %s\n",
        release.artifact.filename.c_str(),
        destination.string().c_str());

    return 0;
}
