# Decisions log

Newest last. Don't reopen a decision without a new reason; add a new entry that supersedes the old one.

| # | Date | Decision | Why |
|---|---|---|---|
| 1 | 2026-11-29 | Maintain a **small patch fork** of Apollo, not a full fork synced with Sunshine, and not a switch to stock Sunshine or Vibepollo. | Apollo hasn't released since 2025-07 and is missing security fixes. A full Sunshine sync is 1,000+ commits into a heavily diverged codebase. Stock Sunshine lacks the built-in virtual display and per-client permissions the owner uses. Vibepollo churns fast, has a single maintainer, and also appears to lack the 2026-09 fixes. |
| 2 | 2026-11-29 | Repo name `apollo-lts`, **public**. | Free Windows CI minutes; GPL. |
| 3 | 2026-11-29 | Standalone repo with Apollo's full git history (not a GitHub "fork"); remotes `apollo` and `sunshine`. | Full history makes cherry-picking security fixes practical. A standalone repo avoids PRs accidentally targeting upstream, and Actions are enabled by default. |
| 4 | 2026-11-29 | **Drop-in replacement**: same exe, service, install dir, config. | Owner keeps settings, apps and paired devices. |
| 5 | 2026-11-29 | Feature is a **general per-app override** of display device options, defaulting to "use global". | Covers Desktop and Virtual Desktop and future apps, and stays backward compatible. |
| 6 | 2026-11-29 | Development on a Linux VM; Windows builds on GitHub Actions; testing on the owner's PC by the owner. | Keeps the owner's gaming PC free of toolchains. Windows-only code can't be built or tested on Linux. |
| 7 | 2026-11-29 | Base = Apollo `master` (2026-05-21), which already contains the GHSA-ph75-mgxh-mv57 backport. | Newest Apollo code, and that critical fix is included. |
| 8 | 2026-11-29 | Versioning `vX.Y.Z-rc.N` (pre-release, CI-verified, not human-tested) → `vX.Y.Z` (stable, owner-tested end to end). First: `v1.0.0-rc.1`. Supersedes the `-lts.N` proposal. Owner authorized publishing RC pre-releases. | Owner's scheme; independent of Apollo numbering and sorts above it. |
| 9 | 2026-11-29 | OpenSSL 4: build a fresh `X509_NAME` for the self-signed host cert instead of `const_cast`-mutating the subject name. | Don't mutate objects OpenSSL 4 exposes as const. |

## Pending owner decisions

- Automatic advisory watching (scheduled task) vs. manual monthly check.
- Whether to offer the per-app feature upstream to Apollo as a PR once stable.
