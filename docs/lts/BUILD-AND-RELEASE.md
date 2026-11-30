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
  `cmake/prep/build_version.cmake` (env vars / git). CI passes the version via `BUILD_VERSION`.
- Packaging: `cpack -G NSIS` (installer) and `cpack -G ZIP` (portable), using `cmake/packaging/windows*.cmake`.
  The installer bundles the SudoVDA driver and a ViGEmBus installer (downloaded at build time from GitHub), and
  registers the service.

## CI workflow to create: `.github/workflows/build-windows.yml`

Requirements:

- Triggers: `pull_request`, `push` to `master`, `workflow_dispatch`, and tags `v*` (release job only on tags).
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

## Scheduled runs

- `build-windows.yml` also runs weekly (Mondays 04:00 UTC) to catch toolchain drift (MSYS2 is rolling). It builds
  the default branch with a `1.0.0-dev.0-g<sha>` version; the release job still runs only on `v*` tags. Scheduled
  runs have their own concurrency group, so pushes to `master` don't cancel them.
- If a scheduled build fails, the `report-scheduled-failure` job opens the issue "Scheduled build failing", or
  comments on it if it is already open. Close it once fixed. This job only runs on a failed scheduled run, so it
  has not run on GitHub yet (its script was tried locally with a stubbed `gh`).
- `advisory-watch.yml`: weekly upstream advisory check, see `UPSTREAM-SYNC.md`.

## Faster builds (caching and skipped runs)

- **ccache** (`mingw-w64-ucrt-x86_64-ccache`, used as CMake's C/C++ compiler launcher). The cache directory is in the
  runner's temp folder, limited to 500 MB, and saved with `actions/cache` right after the build, even if tests or
  packaging fail. Key: OS, branch, hash of `CMakeLists.txt`, `cmake/**`, `tests/CMakeLists.txt` and the workflow, plus
  run ID and attempt (cache entries are immutable). A run restores the newest match for its branch, then `master`'s.
  `CCACHE_COMPILERCHECK=content` makes a new MSYS2 compiler miss. `ccache -svv` prints statistics after each build.
- Every commit changes the version `-D` flags on all files, so hits across commits come from ccache's
  **preprocessor mode** (the file is still preprocessed). Files that use the version are recompiled.
- **Tag builds use no ccache and no npm cache:** release binaries are compiled from source.
- The **weekly scheduled run** recompiles everything (`CCACHE_RECACHE`) and refreshes the cache.
- **Storage:** every run saves its own entry (one full build was about 115 MB on 2026-11-30). GitHub evicts entries
  unused for 7 days, and the least recently used ones above 10 GB per repository. `master` can't read PR caches, so
  the first `master` build after the cache is introduced is cold.
- **What the cache can contain:** compiler outputs and ccache's own metadata. The `build` job reads no secrets, and
  the `sign` and `publish` jobs use no cache. GitHub does not let `master` or tags read caches saved by a PR.
- **Other caches:** MSYS2 pacman packages (`setup-msys2`, already on before; `update: true` still upgrades them on
  each run) and npm downloads (`setup-node`, keyed on `package.json` because `package-lock.json` is not committed).
- **Skipped runs:** pull requests and `master` pushes in which *every* changed file matches `docs/**` or `*.md`
  (repository root only) don't run the workflow, so `sign-selftest` is skipped too. A PR is judged by its whole diff.
  Tag pushes ([GitHub doesn't evaluate path filters for them](https://docs.github.com/en/actions/reference/workflows-and-actions/workflow-syntax)),
  scheduled and manual runs always build. `tests/CMakeLists.txt` copies `docs/configuration.md`, which only the
  excluded `ConfigConsistencyTest` reads. There are no required status checks today; if some are added, skipped
  workflows would leave them pending and block docs-only PRs.

## Release signing (auto-update)

- On `v*` tags: `build` → `sign` → `publish` (details and rotation: `FEATURE-auto-update.md`). The `sign` job uses the
  GitHub environment `release` (owner = required reviewer, deployments only from `v*` tags) and its secret
  `UPDATE_SIGNING_KEY` (Ed25519 private key, PEM). It refuses to sign unless that key's public half equals
  `UPDATE_PUBKEY_PRIMARY_HEX` in `src/update_pubkeys.h`. The release gets `Apollo.exe.sig` next to the installer.
- `sign-selftest` runs `scripts/lts/test-sign-release.sh` on every event (throwaway keys, no secrets).
- The `sign` and `publish` jobs have not run on GitHub yet (they need a tag).

## Versioning

- **Own version line, independent of Apollo's** (Apollo's last numbers: v0.4.6 released, v0.4.8 tag unreleased; `1.0.0` sorts above both, so no "update available" nags).
- `vX.Y.Z-rc.N`: CI green + automated checks, **not yet tested by a human**. Published as a GitHub **pre-release**.
- `vX.Y.Z`: **stable**, only after the owner ran `docs/lts/TESTING.md` end to end on real hardware.
- `X.Y.Z+1` patch = security backports/bug fixes; `X.Y+1.0` minor = features. First: `v1.0.0-rc.1` → `v1.0.0`.
- Non-tag CI builds: `1.0.0-dev.0-g<sha>`.
- RC tags may be created once CI is green on master; stable tags need the owner's explicit OK.

## Release checklist

1. All PRs for the release are merged and CI is green on `master` (a docs-only head commit has no run of its own:
   check the last run before it; the tag build is a full build).
2. `docs/lts/CHANGELOG.md` has an entry; `SECURITY-BACKPORTS.md` is current.
3. Owner OKs the tag → tag → CI produces a draft release.
4. Owner installs the build and runs `TESTING.md`.
5. Owner publishes the release (or asks Claude to, explicitly).

## Learned in phase 1 (2026-11-29)

- First green run: 4th attempt (3 failures, each a real source/toolchain issue, see CHANGELOG "Fixed").
- MSYS2 now ships Boost 1.92 and OpenSSL 4; upstream expects Boost 1.89 EXACT and OpenSSL 3 headers. Fixed minimally
  in-tree. Rolling MSYS2 means future breakage is likely; consider pinning if it recurs.
- Build is ~10 min on `windows-2022`. Artifacts: `Apollo.exe` (NSIS), `Apollo.zip`, `SHA256SUMS.txt`, in one artifact
  `apollo-lts-windows` (~38 MB). Non-tag builds use version `1.0.0-dev.0-g<sha>`; tag builds use the tag.
- **Unit tests run in CI** (since PR #2): `-DBUILD_TESTS=ON`, then `build/tests/test_sunshine.exe` before packaging.
  The build takes ~16 min with tests. `test_http_pairing.cpp` was updated to Apollo's `clientpairingsecret()`.
  Excluded with `--gtest_filter` because they already fail on unmodified Apollo master (stale upstream tests, not
  regressions; fixing them is out of scope):
  - `ConfigConsistencyTest.*`: compares upstream's config docs/UI files, which Apollo changed.
  - `MdnsInstanceNameTests/*`: expects Sunshine's default instance name.
  - `DisplayDeviceConfigTest/ParseRefreshRateOption.*`, `DisplayDeviceConfigTest/DisplayModeRemapping.*`: expect
    upstream's display-mode parsing/remapping; Apollo changed it.
- The `release` job is untested (needs a tag, which requires owner OK).
