# Asset and Binary SDK Fetching Roadmap

## Current State (`build/assets.lua`)
`build/assets.lua` (renamed from `build/fetch.lua`) handles two distinct concerns via `premake5 fetch-assets` and `premake5 clean-assets`:
1. **Prebuilt binary SDKs**: Slang compiler (`dependencies/slang/`) and NVIDIA Nsight Aftermath SDK (`dependencies/aftermath/`).
2. **Runtime sample assets**: Polyhaven HDRIs (`vendor/polyhaven/hdri/`).

## Limitations of the Current Approach
- **No integrity verification**: Downloads rely solely on HTTP 200 status and local filename presence (`TempestCache/<archive>`). Corrupt or partial downloads, or version bumps with the same filename, are not detected.
- **Mixed concerns**: Build-time SDK tools (`slangc`, Aftermath) have different lifecycles and CI caching needs than large runtime art assets (HDRIs, glTF sample models).
- **Platform-specific imperative branches**: Each SDK encodes its own URL/extraction logic in Premake Lua.

## Proposed Far-Future Alternatives
1. **Split SDKs into `premake-fetch` (or a dedicated toolchain manifest)**:
   - Once `premake-fetch` supports archive URLs + SHA-256 verification + prebuilt binary targets, `slang` and `aftermath` can be declared as `FetchContent`-style dependencies alongside C/C++ libraries, inheriting lockfile/version pinning and CI cache keys automatically.
2. **Declarative Asset Manifest + Content-Addressed Store for Runtime Assets**:
   - Move runtime sample assets (`polyhaven` HDRIs, external test textures/models) out of Premake build scripts into a small JSON/TOML asset manifest (e.g. `assets/manifest.json`) with URL, SHA-256 hash, and target relative path.
   - A lightweight standalone script or engine CLI tool can sync assets on demand (or lazily in tests/editor), keeping Premake focused strictly on build graph generation.
