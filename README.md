[English](README.md) | [简体中文](README.zh-CN.md)

# KeygenSDK

A lightweight, modern C++ 20 client SDK for [Keygen CE](https://keygen.sh) licensing on
Windows. It lets C++ applications validate licenses, activate and deactivate machines,
persist license state locally, and verify licenses offline — using CMake and vcpkg for
clean integration.

## Features

- **Online license validation** — validate a license key against the Keygen API.
- **Machine activation / deactivation** — activate a machine, then deactivate it later.
- **Local license persistence** — save and restore activation state across process
  lifetimes, protected with Windows DPAPI.
- **Offline license verification** — verify a checked-out machine file without any
  network access, using Ed25519 signatures and AES-256-GCM.
- **C API bridge** — an `extern "C"` ABI for using the license client from C and other
  FFI languages (built by default; `KEYGENSDK_BUILD_C_API`).

## Requirements

- **C++20** compiler (MSVC; the project is developed with Visual Studio 2026).
- **CMake 3.25+** (Visual Studio 2026 bundles a compatible CMake 4.x).
- **vcpkg** in manifest mode (`x64-windows` or `x86-windows` triplet).
- **Windows (x86 and x64)**.

## Dependencies

Managed through the vcpkg manifest ([`vcpkg.json`](vcpkg.json)):

- `nlohmann-json` — JSON parsing and serialization.
- `openssl` — Ed25519 signature verification and AES-256-GCM decryption for offline
  machine files.

HTTP transport uses the Windows-native **WinHTTP** system API (no external TLS
dependency). Windows builds additionally use `Crypt32` (DPAPI), `bcrypt`, and `advapi32`
for machine identity and local data protection.

## Building

Configure and build with the provided CMake presets:

```powershell
# Point vcpkg at your vcpkg installation
$env:VCPKG_ROOT = "C:\path\to\vcpkg"

# Configure (Visual Studio generator, x64)
cmake --preset vs2026-x64

# Build Debug and Release
cmake --build build-vs --config Debug
cmake --build build-vs --config Release

# Run tests
ctest --test-dir .\build-vs -C Debug --output-on-failure

# 32-bit (x86) build
cmake --preset vs2026-x86
cmake --build build-vs-x86 --config Debug
ctest --test-dir .\build-vs-x86 -C Debug --output-on-failure
```

The C ABI bridge is built by default (`KEYGENSDK_BUILD_C_API=ON`). To also build the C
example target (`KeygenSDKCApiExample`), add `-DKEYGENSDK_BUILD_C_API_EXAMPLE=ON`:

```powershell
cmake --preset vs2026-x64 -DKEYGENSDK_BUILD_C_API_EXAMPLE=ON
cmake --build build-vs --config Debug --target KeygenSDKCApiExample
```

The MSVC runtime library defaults to `/MD`. To link against the static CRT (`/MT`), pass:

```powershell
cmake --preset vs2026-x64 -DKEYGENSDK_MSVC_RUNTIME_LIBRARY="MultiThreaded$<$<CONFIG:Debug>:Debug>"
```

A successful test run reports:

```text
100% tests passed, 0 tests failed
```

## Configuration

All SDK options are passed through the `KeygenSDK::Config` struct:

| Field | Type | Description |
|---|---|---|
| `host` | `std::string` | Keygen server URL. Must use `https://`. |
| `accountId` | `std::string` | Your Keygen account ID. |
| `accountPublicKey` | `std::string` | Hex-encoded Ed25519 account public key. Required only for `verifyOffline()`. |
| `timeoutSeconds` | `long` | HTTP timeout in seconds. Defaults to `15`. |
| `localLicensePath` | `std::filesystem::path` | Where to persist local license state. Empty means the default path. |

The default local license path is:

```text
%LOCALAPPDATA%\KeygenSDK\license.dat
```

```cpp
KeygenSDK::Config config{
    .host = "https://example.com",
    .accountId = "your-account-id",
    .accountPublicKey = "your-account-ed25519-public-key-hex",
    .timeoutSeconds = 15,
    .localLicensePath = "C:/MyApplication/license.dat"
};
```

`accountPublicKey` is only needed when using offline verification; it can be omitted for
online-only workflows. License keys and account-specific values are supplied at runtime
and are never hardcoded into the SDK.

## Quick Start

```cpp
#include <KeygenSDK/KeygenSDK.h>

#include <iostream>

int main() {
    KeygenSDK::Config config{
        .host = "https://example.com",
        .accountId = "your-account-id",
        .accountPublicKey = "your-account-ed25519-public-key-hex",
    };

    KeygenSDK::Client client(std::move(config));

    const KeygenSDK::Result result =
        client.validateOnline("YOUR_LICENSE_KEY");

    if (result.ok) {
        std::cout << "License is valid\n";
    } else {
        std::cout << "Validation failed: "
                  << KeygenSDK::toString(result.error) << '\n';
    }

    return 0;
}
```

## API

### Client

The primary entry point is `KeygenSDK::Client`:

```cpp
class Client {
public:
    explicit Client(Config config);
    ~Client();

    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    Client(Client&&) noexcept;
    Client& operator=(Client&&) noexcept;

    [[nodiscard]] Result validateOnline(const std::string& licenseKey);
    [[nodiscard]] Result activate(const std::string& licenseKey);
    [[nodiscard]] Result verifyOffline();
    [[nodiscard]] Result deactivate();
    [[nodiscard]] Result renewMachineFile();
    [[nodiscard]] Result loadLocalLicense();
    [[nodiscard]] bool hasLocalLicense() const noexcept;
    [[nodiscard]] std::string exportMachineFile() const;
    [[nodiscard]] Result importMachineFile(const std::string& machineFile);
    [[nodiscard]] std::string licenseId() const;
    [[nodiscard]] std::string licenseExpiry() const;
    [[nodiscard]] std::string machineFileExpiry() const;
    [[nodiscard]] std::string localLicensePath() const;
    [[nodiscard]] Result refreshEntitlements();
    [[nodiscard]] std::vector<std::string> entitlements() const;
    [[nodiscard]] bool hasEntitlement(const std::string& code) const;
};
```

`licenseExpiry()` returns the license's own expiry (`data.attributes.expiry`, filled after
`validateOnline`/`activate`); `machineFileExpiry()` returns the checked-out machine file's
TTL expiry (filled after `verifyOffline`); `localLicensePath()` returns the resolved local
license file path. `refreshEntitlements()` fetches and persists the license's entitlement
codes (e.g. `pro`); `entitlements()` and `hasEntitlement(code)` read them.

### Result

Every operation returns a `KeygenSDK::Result`:

```cpp
struct Result {
    bool ok{false};
    ErrorCode error{ErrorCode::Unknown};
    std::string message;

    [[nodiscard]] bool success() const noexcept { return ok; }
    explicit operator bool() const noexcept { return ok; }
};
```

Check `result.ok` (or use `result` directly in a boolean context) to determine success.
On failure, `result.error` and `result.message` describe the cause.

### Error codes

```cpp
enum class ErrorCode {
    None,
    InvalidConfiguration,
    NetworkError,
    InvalidLicense,
    LocalStateNotFound,
    LocalStorageError,
    LicenseExpired,
    LicenseSuspended,
    LicenseRevoked,
    LicenseOverdue,
    MachineLimitReached,
    ActivationFailed,
    OfflineDataMissing,
    OfflineVerificationFailed,
    InvalidResponse,
    ServerError,
    Unknown,
};
```

Use `KeygenSDK::toString(code)` to get a stable, human-readable name for an error code.

### Advanced types

The following lower-level types are also installed as public headers for advanced use:
`HttpClient` / `IHttpClient`, `MachineIdentity`, `MachineFileVerifier`,
`LocalLicenseState`, `ILocalLicenseStore`, `FileLocalLicenseStore`,
`LocalLicenseSerializer`, and `LocalDataProtection`.

## Usage

### Online license validation

Validates a license key against the Keygen `validate-key` endpoint:

```text
POST /v1/accounts/<accountId>/licenses/actions/validate-key
```

```cpp
const KeygenSDK::Result result =
    client.validateOnline("YOUR_LICENSE_KEY");
```

License-specific error conditions (expired, suspended, overdue, and so on) are mapped to
their corresponding `ErrorCode` values.

### Machine activation

`activate()` validates the license, generates a machine fingerprint, creates a machine on
the Keygen server, checks out the machine file, and persists the resulting local license
state:

```cpp
const KeygenSDK::Result result =
    client.activate("YOUR_LICENSE_KEY");

if (result.ok && client.hasLocalLicense()) {
    // The machine is activated and the state is persisted locally.
}
```

The machine fingerprint is derived from the Windows `MachineGuid` (hashed with SHA-256)
and is not raw hardware data.

### Machine deactivation

`deactivate()` removes the remote machine and clears the local state:

```cpp
const KeygenSDK::Result result = client.deactivate();
```

If the remote deactivation succeeds but local cleanup fails, the in-memory activation
state is still cleared.

### Offline license verification

`verifyOffline()` verifies the locally stored machine file without making any HTTP
request:

```cpp
const KeygenSDK::Result result = client.verifyOffline();

if (result.ok) {
    // The offline machine file is valid and unexpired.
}
```

It checks the Ed25519 signature, decrypts and validates the machine payload, verifies its
metadata and machine identity, and returns `LicenseExpired` for expired files.

### Restoring a local license

Restore previously persisted activation state in a later process lifetime:

```cpp
const KeygenSDK::Result result = client.loadLocalLicense();

if (result.ok && client.hasLocalLicense()) {
    // Local license state was restored.
}
```

## Local License Persistence

The persisted state contains the license ID, license key, machine ID, machine
fingerprint, and (after activation) the checked-out machine file.

### Schema

The state uses a versioned JSON representation. The current schema version is `2`:

```json
{
    "version": 2,
    "license": {
        "id": "...",
        "key": "..."
    },
    "machine": {
        "id": "...",
        "fingerprint": "...",
        "file": "..."
    }
}
```

Version `1` (without `machine.file`) is still accepted for backward compatibility with
states persisted before offline machine files were introduced.

### DPAPI protection

The serialized state is protected with the Windows Data Protection API (DPAPI) in the
current-user scope before being written to disk:

```text
LocalLicenseState → JSON → DPAPI → license.dat
```

The SDK does not store the license key or other local license state as plaintext on disk.

### Atomic writes

Saves go through a temporary file that is flushed and then atomically moved over the
target using `MoveFileExW(MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)`. Temporary
files are cleaned up on failure, reducing the risk of leaving a partially written license
file.

## Offline Verification Details

The SDK verifies and decrypts Keygen machine files using the configured account public
key, the local license key, and the machine fingerprint.

The verifier:

- Requires the `MACHINE FILE` wrapper and the `aes-256-gcm+ed25519` algorithm.
- Verifies the Ed25519 signature over `machine/` followed by the encrypted payload.
- Derives the AES-256-GCM key as `SHA256(licenseKey + machineFingerprint)`.
- Decrypts the payload using AES-256-GCM (12-byte IV, 16-byte authentication tag).
- Validates the decrypted JSON:API machine resource, including its non-empty ID and
  `machines` type, plus its `meta.issued`, `meta.expiry`, and `meta.ttl` metadata.
- Reports expired files with `LicenseExpired`.

## Install and Consume

The project exports a CMake package. Install it and consume it from another CMake
project:

```cmake
find_package(KeygenSDK CONFIG REQUIRED)

target_link_libraries(
    MyApplication
    PRIVATE
        KeygenSDK::KeygenSDK
)
```

Then include the public header:

```cpp
#include <KeygenSDK/KeygenSDK.h>
```

The installed package declares `find_dependency` for `nlohmann-json` and `openssl`, so
the consuming project must provide those packages through vcpkg (with the same
`x64-windows` triplet) or otherwise make them available to CMake.

## C API

The SDK ships a C ABI bridge so the license client can be used from C and from languages
with C FFI. It is built by default (`KEYGENSDK_BUILD_C_API=ON`), which installs the
[`keygensdk_c.h`](include/KeygenSDK/keygensdk_c.h) header; build the C example target
(`KeygenSDKCApiExample`) by also setting `-DKEYGENSDK_BUILD_C_API_EXAMPLE=ON`.

```c
#include <KeygenSDK/keygensdk_c.h>

#include <stdio.h>

int main(void) {
    KeygenSDK_Config config = {0};
    config.host = "https://example.com";
    config.account_id = "your-account-id";
    config.timeout_seconds = 15;

    KeygenSDK_Client* client = KeygenSDK_Client_Create(&config, NULL);
    if (!client) {
        return 1;
    }

    KeygenSDK_Result result;
    KeygenSDK_Client_ValidateOnline(client, "YOUR_LICENSE_KEY", &result);
    if (!result.ok) {
        printf("error %d: %s\n", (int)result.error, result.message);
    }

    KeygenSDK_Client_Destroy(client);
    return 0;
}
```

### Functions

| Function | Description |
|---|---|
| `KeygenSDK_Client_Create(config, out_error)` | Creates an opaque client handle (`NULL` on failure; `out_error` receives the reason). |
| `KeygenSDK_Client_Create_Compat(config)` | Backward-compatible wrapper for the original single-argument `Create`. |
| `KeygenSDK_Client_Destroy(client)` | Releases a client handle. |
| `KeygenSDK_Client_ValidateOnline(client, key, out)` | Validates a license key online. |
| `KeygenSDK_Client_Activate(client, key, out)` | Activates a machine. |
| `KeygenSDK_Client_VerifyOffline(client, out)` | Verifies the offline machine file. |
| `KeygenSDK_Client_Deactivate(client, out)` | Deactivates the machine. |
| `KeygenSDK_Client_Renew(client, out)` | Re-validates the stored license and renews the machine-file TTL. |
| `KeygenSDK_Client_LoadLocalLicense(client, out)` | Restores persisted local state. |
| `KeygenSDK_Client_HasLocalLicense(client)` | Returns `1` if a local license is loaded. |
| `KeygenSDK_ErrorCode_ToString(code)` | Returns a human-readable error name. |
| `KeygenSDK_MachineFingerprint(out, size)` | Computes the machine fingerprint (hex). |
| `KeygenSDK_Client_ExportMachineFile(client, out, size, result)` | Writes the checked-out machine file; returns the required size, and `result` distinguishes "no file" from errors. |
| `KeygenSDK_Client_ImportMachineFile(client, file, out)` | Imports and persists a checked-out machine file. |
| `KeygenSDK_Client_GetLicenseInfo(client, out)` | Fills `KeygenSDK_LicenseInfo` with license ID, license expiry, and machine-file expiry. |
| `KeygenSDK_Client_GetLocalLicensePath(client, out, size)` | Writes the resolved local license file path (UTF-8). |
| `KeygenSDK_Client_GetEntitlements(client, out, size)` | Writes the space-separated entitlement codes; returns the required size. |
| `KeygenSDK_Client_HasEntitlement(client, code)` | Returns `1` if the license has the given entitlement code. |
| `KeygenSDK_UpdateClient_Create(config, out_error)` | Creates an update client (`NULL` on failure). |
| `KeygenSDK_UpdateClient_Destroy(client)` | Releases an update client. |
| `KeygenSDK_UpdateClient_CheckForUpdate(client, out, result)` | Checks for the latest upgrade. |
| `KeygenSDK_UpdateClient_DownloadUpdate(client, release, destination, on_progress, user_data, cancel, result)` | Downloads the release artifact (streaming, atomic replace). |
| `KeygenSDK_UpdateClient_VerifyArtifact(client, file, release, result)` | Verifies the artifact's Ed25519ph signature and SHA-512 checksum. |

### Types

- `KeygenSDK_Config` mirrors `KeygenSDK::Config`; every string field is a `const char*`,
  and `local_license_path` may be `NULL` to use the default path.
- `KeygenSDK_Result` holds `ok` (`int`), `error` (`KeygenSDK_ErrorCode`), and a
  NUL-terminated `message[256]`.
- `KeygenSDK_ErrorCode` mirrors `KeygenSDK::ErrorCode` with `KEYGENSDK_ERROR_*` values.
- `KeygenSDK_LicenseInfo` holds `license_id[128]`, `expiry[64]` (license expiry), and
  `machine_file_expiry[64]` (machine-file TTL expiry); each is empty when unknown.
- `KeygenSDK_UpdateConfig` mirrors `KeygenSDK::UpdateConfig`; string fields are UTF-8
  `const char*` and may be `NULL`.
- `KeygenSDK_ReleaseInfo` holds the release + artifact fields (fixed-size UTF-8 `char[]`
  buffers); zero-initialize before use.
- `KeygenSDK_DownloadProgress` reports `downloaded_bytes` / `total_bytes`; the
  `KeygenSDK_DownloadProgressCallback` passes a `user_data` pointer.

All `const char*` string fields (including `local_license_path`) are UTF-8. The bridge
catches every exception internally and reports it as `KEYGENSDK_ERROR_UNKNOWN`, so calls
never propagate exceptions across the C boundary.

The bridge uses `extern "C"` and no C++ types, so it can be called from C, C#, Rust, and
other FFI languages. The header is installed only when the C API is enabled.

## Software Updates (Distribute)

The SDK can check Keygen Distribute for the latest release, download the artifact, and
verify its integrity (SHA-512 checksum) and authenticity (Ed25519ph signature) using
`KeygenSDK::UpdateClient`:

```cpp
#include <KeygenSDK/UpdateClient.h>

KeygenSDK::UpdateConfig config;
config.accountId = "...";
config.productId = "...";
config.currentVersion = "1.0.0";
config.licenseKey = "...";       // optional for OPEN distribution
config.publicKey = "...";        // Ed25519 public key (hex) for verification

KeygenSDK::UpdateClient client(std::move(config));

KeygenSDK::ReleaseInfo release;
const auto check = client.checkForUpdate(release);       // NoUpdateAvailable when up to date
const auto download = client.downloadUpdate(release, "update.pkg");
const auto verified = client.verifyArtifact("update.pkg", release);
```

- `checkForUpdate` calls `GET /v1/accounts/{account}/releases/{currentVersion}/upgrade`
  and returns `ErrorCode::NoUpdateAvailable` when already up to date.
- `downloadUpdate` streams to a `.part` file and atomically renames on success; it follows
  the artifact's `303` redirect and strips the `Authorization` header on cross-origin hops.
- `verifyArtifact` verifies the artifact's `signature` (Ed25519ph) against
  `config.publicKey` and, when present, its `checksum` (SHA-512).
  `UpdateVerifier::sha256File` additionally exposes a SHA-256 helper.

## Testing

The project uses a lightweight custom test harness (no GoogleTest) and a fake HTTP client,
so the suite runs without a live Keygen server.

Run the suite with:

```powershell
ctest --test-dir .\build-vs -C Debug --output-on-failure
```

The suite covers online validation (valid, expired, suspended, overdue, invalid licenses;
HTTP and server failures; invalid responses), machine activation and deactivation
(success and failure paths), local persistence (serialization, schema versions, DPAPI,
atomic replacement, temporary-file cleanup, tampered data), and offline machine-file
verification (Ed25519 and AES-256-GCM, timestamps, TTL, fingerprint and machine-ID
matching).

## Security Notes

The SDK does not hardcode license keys, account credentials, authentication tokens, or
private keys. Local license state is protected with Windows DPAPI, and machine
identification uses a hashed fingerprint rather than raw hardware data. Client-side
verification is not a substitute for server-side license enforcement.

## License

This project is licensed under the MIT License. See [LICENSE](LICENSE) for details.
