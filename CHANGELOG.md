# Changelog

All notable changes to KeygenSDK are documented in this file.

## [1.1.0] - 2026-12-06

### Added
- `KeygenSDK::UpdateClient` for Keygen Distribute: `checkForUpdate`,
  `downloadUpdate`, and `verifyArtifact` (Ed25519ph signature + SHA-512 checksum).
- `KeygenSDK::UpdateVerifier` with `sha256File` / `sha512FileBase64`.
- Streaming `IHttpClient::download` with progress, cancellation, and `303` redirect
  handling that strips `Authorization` on cross-origin hops.
- C API `KeygenSDK_UpdateClient_*` plus `KeygenSDK_UpdateConfig`,
  `KeygenSDK_ReleaseInfo`, and `KeygenSDK_DownloadProgress`.
- Examples: `examples/update/main.cpp` and `examples/c_api_update/main.c`.

## [1.0.9] - 2026-12-04

### Added
- `Client::refreshEntitlements()`, `Client::entitlements()`, and
  `Client::hasEntitlement(code)` to fetch and read the license's entitlement codes.
- C API `KeygenSDK_Client_GetEntitlements` and `KeygenSDK_Client_HasEntitlement`.

### Changed
- Local license state schema bumped from v3 to v4: entitlement codes are persisted.
  Deserialization still accepts v1/v2/v3 (their entitlements read as empty).

## [1.0.8] - 2026-12-03

### Changed
- Local license state schema bumped from v2 to v3: `licenseExpiry` (the license's real
  expiry from `validate-key`) is now persisted, so it survives restart and offline reads.
  Deserialization still accepts v1/v2 (their `licenseExpiry` reads as empty).

## [1.0.7] - 2026-12-02

### Changed
- Replaced libcurl with the Windows-native **WinHTTP** as the HTTP transport
  (`src/WinHttpClient.cpp`), removing the `curl` (and `zlib`) dependency. The SDK links
  `winhttp` and the installed package no longer declares `find_dependency(CURL)`.

### Removed
- The curl-backed `HttpClient` class and `src/HttpClient.cpp` (the `IHttpClient` /
  `HttpResponse` / `HttpHeaders` types are kept).

## [1.0.6] - 2026-12-01

### Added
- `Client::renewMachineFile()` and C API `KeygenSDK_Client_Renew`: re-validate the stored
  license and check out a fresh machine file for the existing machine (renews the
  machine-file TTL) — the subscription-license offline-renewal flow.

## [1.0.5] - 2026-11-30

### Added
- `Client::machineFileExpiry()` and a corrected `Client::licenseExpiry()` (real license
  expiry from `data.attributes.expiry`).
- `Client::localLicensePath()` and C API `KeygenSDK_Client_GetLocalLicensePath`.
- `KeygenSDK_LicenseInfo` gained a `machine_file_expiry` field.
- `KeygenSDK_Client_ExportMachineFile` gained a `KeygenSDK_Result*` out parameter.
- `KeygenSDK_Client_Create_Compat(config)` compatibility macro.

### Fixed
- Strict licenses now activate: `validate-key` sends `meta.scope.fingerprint`, and
  `NO_MACHINE` is treated as "valid, awaiting activation".
- `KeygenSDK_Client_Create` resets `*out_error` to `KEYGENSDK_ERROR_NONE` on success.
- C4819: MSVC sources compile with `/utf-8`.
- The C ABI bridge reports `exception.what()` (UTF-8) instead of a generic "internal error".
- Tests keep `assert` active in Release builds (`/UNDEBUG`); CTest timeout is 180s.

### Changed
- `KeygenSDK_Client_Create(config)` → `KeygenSDK_Client_Create(config, out_error)` is a
  breaking change, so this release is 1.1.0.

## [1.0.4] - 2026-11-15

### Added
- C++ `Client`: `exportMachineFile()`, `importMachineFile()`, `licenseId()`, and
  `licenseExpiry()` for machine-file transfer and license metadata.
- C API: `KeygenSDK_MachineFingerprint`, `KeygenSDK_Client_ExportMachineFile`,
  `KeygenSDK_Client_ImportMachineFile`, `KeygenSDK_Client_GetLicenseInfo`, and the
  `KeygenSDK_LicenseInfo` struct.
- Tests for the new fingerprint, machine-file export/import, and license-info APIs.

### Changed
- The C ABI bridge is now built by default (`KEYGENSDK_BUILD_C_API` defaults to `ON`), so
  the C header and C ABI symbols are part of a normal build.
- The C example target moved behind `KEYGENSDK_BUILD_C_API_EXAMPLE` (default `OFF`), so a
  default build no longer requires a C compiler.

## [1.0.3] - 2026-11-15

### Added
- C ABI bridge: `keygensdk_c.h`, the `KEYGENSDK_BUILD_C_API` CMake option, and the
  `KeygenSDKCApiExample` C example target.
- `KeygenSDK_Client_Create` gained an optional `out_error` parameter so callers can
  distinguish a configuration error (`KEYGENSDK_ERROR_INVALID_CONFIGURATION`) from an
  allocation failure (`KEYGENSDK_ERROR_UNKNOWN`).

### Fixed
- `CMAKE_MSVC_RUNTIME_LIBRARY` is now only assigned when not already defined, so
  consumers that pull the SDK in via `add_subdirectory()` keep their own CRT setting.

### Testing
- Added `tests/test_c_api.cpp` covering: NULL config, invalid UTF-8 path, a Chinese path,
  the 17 error-code ↔ string mappings, and NULL-client operations.

## [1.0.2] - 2026-11-15

### Fixed
- The MSVC runtime library is now applied globally via `CMAKE_MSVC_RUNTIME_LIBRARY`, so
  the library, tests, and examples all use the same CRT, and it no longer overrides a
  parent project's setting when the SDK is consumed via `add_subdirectory()`.
- An invalid UTF-8 `local_license_path` now makes `KeygenSDK_Client_Create` fail with
  `KEYGENSDK_ERROR_INVALID_CONFIGURATION` instead of silently falling back to the
  default path.

## [1.0.1] - 2026-11-15

### Fixed
- The C ABI bridge catches all exceptions internally (reported as
  `KEYGENSDK_ERROR_UNKNOWN`) instead of letting them cross the `extern "C"` boundary.
- `local_license_path` is converted from UTF-8 to a wide path on Windows, fixing garbled
  non-ASCII paths (e.g. Chinese).
- The MSVC runtime library is configurable via `KEYGENSDK_MSVC_RUNTIME_LIBRARY`
  (`/MD` vs `/MT`).

## [1.0.0] - 2026-11-08

### Added
- C++20 client SDK for Keygen CE licensing (Windows x86/x64).
- Online license validation (`Client::validateOnline`) via the Keygen `validate-key` endpoint.
- Machine activation and deactivation (`Client::activate`, `Client::deactivate`).
- Machine fingerprint generation (`MachineIdentity`) from the Windows MachineGuid (SHA-256).
- Local license state persistence (`LocalLicenseState`, `LocalLicenseSerializer`).
- Windows DPAPI protection of local license data (`LocalDataProtection`).
- Atomic-safe file persistence with temporary-file cleanup (`FileLocalLicenseStore`).
- Offline machine file verification (`MachineFileVerifier`, `Client::verifyOffline`) using
  Ed25519 signature verification and AES-256-GCM decryption, matching Keygen's
  `aes-256-gcm+ed25519` machine file format.
- CMake package export (`find_package(KeygenSDK CONFIG)` / `KeygenSDK::KeygenSDK`).
- Native lightweight test suite (no GoogleTest).

### Fixed
- CMake package config now declares `find_dependency` for `nlohmann_json` and `OpenSSL`
  (previously only `CURL`), so downstream `find_package(KeygenSDK)` resolves all
  transitive dependencies.

### Testing
- Debug and Release builds pass the native test suite via CTest
  (`100% tests passed, 0 tests failed`).

### Documentation
- README: corrected a code fence, documented the `openssl` dependency, updated the local
  license JSON schema version to `2`, documented `Config::accountPublicKey`, and
  clarified the MIT license and downstream vcpkg requirement.

### Platform Support
- Windows (x86 and x64). vcpkg manifest mode (`x64-windows` / `x86-windows` triplet).

### Known Limitations
- `Client::activate` does not clean up the remote machine if the machine-file checkout
  fails after machine creation.
- `ErrorCode::MachineLimitReached` is defined but not currently returned by validation.
- The HTTP client does not cap the response body size.
