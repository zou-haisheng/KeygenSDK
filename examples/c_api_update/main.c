#include <KeygenSDK/keygensdk_c.h>

#include <stdio.h>

int main(void) {
    KeygenSDK_UpdateConfig config = {0};
    config.account_id = "YOUR_ACCOUNT_ID";
    config.product_id = "YOUR_PRODUCT_ID";
    config.current_version = "1.0.0";
    config.channel = "stable";
    config.license_key = "YOUR_LICENSE_KEY";            /* optional for OPEN distribution */
    config.public_key = "YOUR_ED25519_PUBLIC_KEY_HEX";  /* for signature verification */

    KeygenSDK_UpdateClient* client =
        KeygenSDK_UpdateClient_Create(&config, NULL);
    if (!client) {
        printf("Failed to create update client\n");
        return 1;
    }

    /* 1. Check for the latest upgrade. */
    KeygenSDK_ReleaseInfo release = {0};
    KeygenSDK_Result result;
    KeygenSDK_UpdateClient_CheckForUpdate(client, &release, &result);

    if (!result.ok) {
        if (result.error == KEYGENSDK_ERROR_NO_UPDATE_AVAILABLE) {
            printf("Already up to date.\n");
        } else {
            printf("Update check failed: %s\n", result.message);
        }
        KeygenSDK_UpdateClient_Destroy(client);
        return result.error == KEYGENSDK_ERROR_NO_UPDATE_AVAILABLE ? 0 : 1;
    }

    printf("Update available: %s\n", release.version);

    /* 2. Download the artifact (streams to disk, atomic replace). */
    KeygenSDK_UpdateClient_DownloadUpdate(
        client, &release, "update.pkg", NULL, NULL, NULL, &result);
    if (!result.ok) {
        printf("Download failed: %s\n", result.message);
        KeygenSDK_UpdateClient_Destroy(client);
        return 1;
    }

    /* 3. Verify integrity (SHA-512) and authenticity (Ed25519ph). */
    KeygenSDK_UpdateClient_VerifyArtifact(
        client, "update.pkg", &release, &result);
    if (!result.ok) {
        printf("Verification failed: %s\n", result.message);
        KeygenSDK_UpdateClient_Destroy(client);
        return 1;
    }

    printf("Downloaded and verified %s\n", release.artifact_filename);

    KeygenSDK_UpdateClient_Destroy(client);
    return 0;
}
