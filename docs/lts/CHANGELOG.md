# apollo-lts changelog

Changes relative to upstream Apollo `master` (ClassicOldSong/Apollo @ 2026-05-21).
Format: one section per tag; an `Unreleased` section collects merged changes.

## Unreleased

### Added
- Fork documentation (`CLAUDE.md`, `docs/lts/`).
- GitHub Actions workflow `build-windows.yml`: MSYS2 UCRT64 build, NSIS installer + ZIP artifacts, draft release on
  `v*-lts.*` tags.
- `-lts` suffix on the version string (`cmake/prep/build_version.cmake`).

### Fixed (build only, needed for Windows CI on current MSYS2)
- `cmake/dependencies/Boost_Sunshine.cmake`: accept a newer system Boost (MSYS2 has 1.92) instead of `EXACT` 1.89.
- `src/crypto.cpp`: OpenSSL 4 const-correctness (ASN1 accessors, `const_cast` for `X509_NAME`).
- `src/video.cpp`: AMF `profile` option read a nonexistent `config_t::profile`; now always `"high"`.

### Inherited from Apollo master (not in any Apollo release)
- Backport of GHSA-ph75-mgxh-mv57 / CVE-2026-32253 (critical: authentication bypass via improper client certificate
  validation).
- Community fixes merged upstream between 2025-08 and 2026-05 (AMD AMF/VAAPI rate control, Wayland timestamps, state
  file corruption fix, Boost hash update, and others).
