# apollo-lts changelog

Changes relative to upstream Apollo `master` (ClassicOldSong/Apollo @ 2026-05-21).
Format: one section per tag; an `Unreleased` section collects merged changes.

## Unreleased

### Added
- Fork documentation (`CLAUDE.md`, `docs/lts/`).

### Inherited from Apollo master (not in any Apollo release)
- Backport of GHSA-ph75-mgxh-mv57 / CVE-2026-32253 (critical: authentication bypass via improper client certificate
  validation).
- Community fixes merged upstream between 2025-08 and 2026-05 (AMD AMF/VAAPI rate control, Wayland timestamps, state
  file corruption fix, Boost hash update, and others).
