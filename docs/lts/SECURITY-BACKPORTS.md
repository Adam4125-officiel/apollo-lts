# Security backports tracker

Every Sunshine/Apollo security advisory published since Apollo's last upstream merge is listed here, including
ones that turn out not to apply. Rules are in `CLAUDE.md` → "Security backport rules".

**Baseline facts (checked 2026-11-29):**
- Apollo's last stable release: v0.4.6 (2025-07-13). Last pre-release: v0.4.7-alpha.1 (2025-08-12). A `v0.4.8` tag exists (2025-09-27) but was never released.
- Apollo `master` last merged `sunshine/master` on 2025-09-26. About 1,015 Sunshine commits since.
- Apollo `master` last commit: 2026-05-21 (backport of GHSA-ph75-mgxh-mv57). No later activity.
- No Apollo release contains anything after 2025-08.

**Status values:** `todo` → `analyzing` → `n/a` (with reason) | `ported` (PR merged) → `verified` (owner tested).

## Advisories to handle

| Advisory | CVE | Severity | Published | Summary | Platform | In Apollo master? | Status | Upstream fix | Our commit | Notes |
|---|---|---|---|---|---|---|---|---|---|---|
| [GHSA-ph75-mgxh-mv57](https://github.com/LizardByte/Sunshine/security/advisories/GHSA-ph75-mgxh-mv57) | CVE-2026-32253 | critical | 2026-05-21 | Auth bypass via improper client certificate validation | all | **yes**, merged 2026-05-21 (PR #1496) | todo: verify | Sunshine v2026.516 | inherited | Not in any Apollo release, so the installed 0.4.6 is vulnerable. Building master fixes it; still review the backport for completeness. |
| [GHSA-6w33-pjh7-p77c](https://github.com/LizardByte/Sunshine/security/advisories/GHSA-6w33-pjh7-p77c) | — | high | 2026-09-07 | Improper validation of Unicode input packets | all | no | in review (same PR as GHSA-26q2) | [1583e7c4](https://github.com/SunshineStream/Sunshine/commit/1583e7c4a7e99538c7700315a1d2a2101c6d2812) | fddcf3d1 (with GHSA-26q2) | Same upstream fix as GHSA-26q2: `UTF8_TEXT_EVENT_MAGIC` packets must fit the received buffer and carry at most 32 bytes of text. Apollo's `passthrough(PNV_UNICODE_PACKET)` trusted the declared size. **Verified:** CI build; `ValidatesUnicodePacketBoundsWithoutOverflow` passing in CI. **Not verified:** live text input (owner: TESTING.md S3). |
| [GHSA-6jvv-jqr7-m6m3](https://github.com/LizardByte/Sunshine/security/advisories/GHSA-6jvv-jqr7-m6m3) | CVE-2026-111044 | high | 2026-09-07 | Disabled clients can bypass revocation with a derived client certificate | all | no | in review (branch `sec/GHSA-6jvv-jqr7-m6m3`) | [4d768847](https://github.com/SunshineStream/Sunshine/commit/4d768847fcd88cc94ac745c4611715c67d7d67e1) | 451b1ca4 (hand port, partial) | Apollo has no "disable client" control, so the advisory's bypass scenario does not exist; unpairing removes the stored cert and with it all trust. The underlying flaw does exist: `cert_chain_t::verify` accepted any cert chaining to a paired cert (mapped to that client's permissions, so no privilege change). Ported as hardening: exact-certificate match (`X509_cmp`), and a mutex between cert-chain rebuilds and TLS verification. Not ported: PEM canonicalization (Apollo never compares cert text) and upstream's enabled-flag logic. **Verified:** Windows CI build; 2 adapted tests (`CryptoClientAuthTest`) passing in CI. **Not verified:** real clients still connect without re-pairing (owner: TESTING.md A4, A5, S2). |
| [GHSA-36ff-frg7-492f](https://github.com/LizardByte/Sunshine/security/advisories/GHSA-36ff-frg7-492f) | — | high | 2026-09-07 | Pairing PIN can be applied to an unintended client session | all | no | in review (branch `sec/GHSA-36ff-frg7-492f`) | [ccf97e38](https://github.com/SunshineStream/Sunshine/commit/ccf97e38796be6cfcbff0ef248a684d39e181eba) | 76789541 (hand port) | Vulnerable path present: Apollo's `nvhttp::pin()` applied the PIN to `std::begin(map_id_sess)`. Ported: per-session pairing id, expiry, 32-session cap, duplicate-uniqueid refusal, `pin(pairing_id, ...)`, `GET`/`DELETE /api/pin`, locking. Apollo-specific: OTP path uses the same insert and finishes under the same lock (never listed as pending); the device name stays optional. Web UI: Apollo's own PIN page gained a pending-request picker (English strings only). **Verified:** Windows CI build; 7 adapted `PairingSessionRegistryTest` cases and the existing `PairingTest` passing in CI; web UI built in CI. **Not verified:** UI flow and real PIN/OTP pairing (owner: TESTING.md S1, plus the extra checks in the PR). Behavior change: while a PIN request is pending, a second pairing attempt from a client with the same uniqueid gets HTTP 409 until it is approved, rejected in the UI, or expires (5 min). |
| [GHSA-26q2-58j6-qmvv](https://github.com/LizardByte/Sunshine/security/advisories/GHSA-26q2-58j6-qmvv) | — | high | 2026-09-07 | Improper input packet validation causes out-of-bounds heap write | all | no | in review (branch `sec/GHSA-26q2-58j6-qmvv`) | [1583e7c4](https://github.com/SunshineStream/Sunshine/commit/1583e7c4a7e99538c7700315a1d2a2101c6d2812) | fddcf3d1 (hand port) | Vulnerable path present (Apollo `input::passthrough` queued packets unchecked; Apollo's permission switch also read the header unchecked). Validation added in new `src/input_validation.h`, called first in `passthrough`. **Verified:** Windows CI build; 5 upstream regression tests ported (`InputPacketValidationTest`) and passing in CI; code-path review. **Not verified:** upstream queue-ingress test not ported (needs Sunshine-only test hooks); no live streaming test (owner: TESTING.md A6, S3, S4). |
| [GHSA-c428-87f8-rrv5](https://github.com/LizardByte/Sunshine/security/advisories/GHSA-c428-87f8-rrv5) | — | medium | 2026-09-07 | Unauthenticated DoS via short ENet control packet | all | no | in review (branch `sec/GHSA-c428-87f8-rrv5`) | [82bccdf6](https://github.com/SunshineStream/Sunshine/commit/82bccdf69894ee03ac422cc787f1ac9654da359d) | 40dc9ebf (cherry-pick -x) | Vulnerable path present (Apollo's ENet receive loop in `src/stream.cpp` was identical to upstream). Code applied cleanly; only the test file's include block needed a manual merge. **Verified:** Windows CI build; 4 upstream regression tests (`ControlPacketTests`) passing in CI. **Not verified:** no live session test (owner: TESTING.md A6, S4). |
| [GHSA-fp6g-27w5-489j](https://github.com/LizardByte/Sunshine/security/advisories/GHSA-fp6g-27w5-489j) | — | high | 2026-09-15 | Untrusted GUI modules can execute with Sunshine's Linux capabilities | Linux | no | todo: likely n/a | Sunshine v2026.914 | | Linux-only. Our builds are Windows-only. Mark n/a after confirming. |

## Older advisories: confirm they're in Apollo

These predate or overlap Apollo's last merge. They are probably fixed, but confirm each one against the code and
record the evidence (commit SHA).

| Advisory | CVE | Severity | Published | Summary | Status | Evidence |
|---|---|---|---|---|---|---|
| [GHSA-6p7j-5v8v-w45h](https://github.com/LizardByte/Sunshine/security/advisories/GHSA-6p7j-5v8v-w45h) | CVE-2025-54081 | medium | 2025-09-23 | Unquoted service path in SunshineService → local SYSTEM code execution | todo | Apollo's service is `ApolloService`; check its install script and quoting. |
| [GHSA-39hj-fxvw-758m](https://github.com/LizardByte/Sunshine/security/advisories/GHSA-39hj-fxvw-758m) | CVE-2025-53095 | critical | 2025-06-30 | Application-wide CSRF in the web UI → command injection as admin | todo | Apollo has a "Merge commit from fork" on 2025-06-27; likely this. Apollo's web UI/auth differs, so verify. |
| [GHSA-x97g-h2vp-g2c5](https://github.com/LizardByte/Sunshine/security/advisories/GHSA-x97g-h2vp-g2c5) | CVE-2025-53096 | medium | 2025-06-30 | Clickjacking in the web UI | todo | |
| [GHSA-3hrw-xv8h-9499](https://github.com/LizardByte/Sunshine/security/advisories/GHSA-3hrw-xv8h-9499) | CVE-2024-51738 | high | 2025-01-18 | Pairing request order not enforced | todo | |

## Watching for new advisories

- Sunshine advisories: https://github.com/SunshineStream/Sunshine/security/advisories
- Apollo advisories: https://github.com/ClassicOldSong/Apollo/security/advisories
- Check at least monthly, and whenever Sunshine publishes a release marked "security". A scheduled task may do this
  automatically (owner decision pending, see `DECISIONS.md`).
- For each new advisory: add a row here first, then branch `sec/<GHSA-id>`.
