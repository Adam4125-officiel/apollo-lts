# Build & release

## Facts about upstream (checked 2026-11-29)

- Apollo `master` has **no CI build workflow** in `.github/workflows/`. A `release.yml` exists only on a side branch
  (`codex/add-release-workflow`) that was never merged to master. We need our own workflow.
- Windows build toolchain (from `docs/building.md`): MSYS2 **UCRT64**, CMake ≥ 3.25, Ninja, GCC 13+.
  MSYS2 packages: `git mingw-w64-ucrt-x86_64-{boost,cmake,cppwinrt,curl-winssl,MinHook,miniupnpc,nsis,onevpl,openssl,opus,toolchain,nlohmann_json}`
  (+ `ninja` if not pulled in by the toolchain).
- **Node.js:** use the official MSVC-built Node, for example via `actions/setup-node`, and make sure `npm` is on
  `PATH` for CMake. **Don't** use MSYS2's `mingw-w64-ucrt-x86_64-nodejs`, since gcc-16's libstdc++ has a
  `std::bad_weak_ptr` regression that crashes Node.
- Clone with submodules (`--recurse-submodules`). Submodules include libdisplaydevice, moonlight-common-c,
  ViGEmClient, Simple-Web-Server, nanors, nvapi SDK, googletest and build-deps.
- Version: `CMakeLists.txt` declares `project(Apollo VERSION 0.0.0 ...)`. The real version comes from
  `cmake/prep/build_version.cmake` (env vars / git). Read it before choosing how the `-lts.N` suffix gets injected.
- Packaging: `cpack -G NSIS` (installer) and `cpack -G ZIP` (portable), using `cmake/packaging/windows*.cmake`.
  The installer bundles the SudoVDA driver and a ViGEmBus installer (downloaded at build time from GitHub), and
  registers the service.

## CI workflow to create: `.github/workflows/build-windows.yml`

Requirements:

- Triggers: `pull_request`, `push` to `master`, `workflow_dispatch`, and tags `v*-lts.*` (release job only on tags).
- `permissions: contents: read` by default; `contents: write` only for the release job.
- Pin third-party actions to commit SHAs.
- Steps: checkout (submodules: recursive, fetch-depth: 0 for versioning) → `msys2/setup-msys2` (UCRT64, install the
  package list, cache) → `actions/setup-node` (LTS) → configure `cmake -B build -G Ninja -S . -DCMAKE_BUILD_TYPE=Release`
  → `ninja -C build` → build and run unit tests (`test_sunshine`; skip tests that need a GPU or display and document
  which) → `cpack -G NSIS` and `cpack -G ZIP` → upload artifacts.
- Release job (tags only): create a **draft** GitHub release with the installer, the zip and SHA256 checksums. The
  owner publishes it manually.
- No signing (no certificate). The release notes must say builds are unsigned.

Expect the first runs to fail. Upstream hasn't built master in CI since the Sunshine merge, and dependency hashes
(e.g. Boost) have needed fixing before. Fix the build minimally, and only enough to get green.

## Versioning

- Tag format: `vX.Y.Z-lts.N`. Upstream has an unreleased tag `v0.4.8` (2025-09-27, no GitHub release); master is 24 commits past it. Proposed first tag: `v0.4.9-lts.1` (avoids sorting below `v0.4.8` under semver and avoids an upstream update checker treating us as older). Decide after reading `build_version.cmake` and any update-check code in the web UI.
  Confirm with the owner before tagging.
- Version visible in the web UI and log must include `-lts.N`.

## Release checklist

1. All PRs for the release are merged and CI is green on `master`.
2. `docs/lts/CHANGELOG.md` has an entry; `SECURITY-BACKPORTS.md` is current.
3. Owner OKs the tag → tag → CI produces a draft release.
4. Owner installs the build and runs `TESTING.md`.
5. Owner publishes the release (or asks Claude to, explicitly).

## Learned in phase 1 (2026-11-29)

- First green run: 4th attempt (3 failures, each a real source/toolchain issue, see CHANGELOG "Fixed").
- MSYS2 now ships Boost 1.92 and OpenSSL 4; upstream expects Boost 1.89 EXACT and OpenSSL 3 headers. Fixed minimally
  in-tree. Rolling MSYS2 means future breakage is likely; consider pinning if it recurs.
- Build is ~10 min on `windows-2022`. Artifacts: `Apollo.exe` (NSIS), `Apollo.zip`, `SHA256SUMS.txt`, in one artifact
  `apollo-lts-windows` (~38 MB). Non-tag builds use version `0.4.9-lts.0-g<sha>`; tag builds use the tag.
- **Unit tests are not in CI.** `tests/unit/test_http_pairing.cpp` does not compile against `src/nvhttp.h`
  (`clientpairingsecret` signature changed; tests still pass an `add_cert` queue). Follow-up: fix the tests, then
  re-add a `build-tests` job (`-DBUILD_TESTS=ON`, `ninja test_sunshine`, run `tests/test_sunshine.exe`, skipping any
  GPU/display tests).
- The `release` job is untested (needs a tag, which requires owner OK).
