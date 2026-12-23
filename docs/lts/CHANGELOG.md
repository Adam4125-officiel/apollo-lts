# apollo-lts changelog

Changes relative to upstream Apollo `master` (ClassicOldSong/Apollo @ 2026-05-21).
Format: one section per tag; an `Unreleased` section collects merged changes.

## Unreleased

## v1.2.0 (2026-12-23, stable)

Same code as `v1.2.0-rc.1`. The owner used it with Moonlight Desktop LTS 1.0.0-rc.3 on real hardware (monitor names, switching,
mouse following; `TESTING.md` M) and reported it working.

## v1.2.0-rc.1 (2026-12-23, pre-release, not human-tested)

### Added
- Host API for clients: list the host's monitors by name and switch the running stream to one of them
  (`/actions/displays`), optionally moving the mouse cursor there. Needs the keyboard input permission, like the existing Ctrl+Alt+Shift+F1..F13 shortcut, which
  is unchanged. Nothing changes for clients that don't use it. See `FEATURE-display-list.md`.
- Web UI: a link to [Moonlight Desktop LTS](https://github.com/Adam4125-officiel/moonlight-desktop-lts/releases), an
  unofficial Windows client, and the one-time PIN text now names it next to Artemis (English, French,
  Portuguese (Brazil), Swedish and Chinese). The "Desktop: Coming soon..." entry is gone.

## v1.1.0 (2026-12-17, stable)

Same code as `v1.1.0-rc.1`. Tested by the owner on real hardware: emergency stop hotkey (`TESTING.md` H) and the
default audio device restore (`TESTING.md` E), both reported working.

## v1.1.0-rc.1 (2026-12-17, pre-release, not human-tested)

### Added
- Emergency stop hotkey (off by default; web UI → General): Ctrl+Alt+Shift+F12 on the PC's own keyboard ends the
  running session the same way as quitting the app from the client, so physical monitors turned off by a virtual
  display come back. A second press within 5 s turns every monitor on (Extend). Keys sent from a streaming client are
  ignored. Doesn't work on the lock screen or a UAC prompt. See `FEATURE-emergency-hotkey.md`.

### Fixed
- After a stream, the default playback device could end up on Steam Streaming Speakers (or another device) instead of
  the one you had before, typically when the default is a monitor's speakers: changing the display at the start or
  end of the stream briefly removes the monitor's audio device and Windows picks another default (likely cause, to
  be confirmed on real hardware). Apollo now remembers the default from before it touched the displays, never
  restores Steam Streaming Speakers, puts your device back if Windows falls back to Steam Streaming Speakers within
  a minute after the stream, and logs which device it records and restores.

## v1.0.1 (2026-12-12, stable)

Same code as `v1.0.1-rc.1`. Promoted by the owner without a manual hardware test, after CI and a code review of every change (DECISIONS #37).

## v1.0.1-rc.1 (2026-12-12, pre-release, not human-tested)

### Security
- Hardening backported from upstream Sunshine fixes that shipped without an advisory (details and the full review in
  `SECURITY-BACKPORTS.md`):
  - Pairing an already paired client again no longer adds a second entry with the same certificate. Before, unpairing
    one of the two entries left the client trusted. Entries duplicated by earlier versions are not removed
    automatically: check the client list once and unpair any duplicate.
  - After a failed or abandoned pairing attempt (e.g. a wrong OTP), the client can retry right away instead of getting
    "already exists" for 5 minutes.
  - Hex config values longer than their type no longer overflow a buffer.
  - Audio and video UDP receives no longer share one endpoint.

### Changed
- CI: non-tag Windows builds cache compiler output (ccache) and npm downloads, and docs-only pull requests and
  `master` pushes no longer build. Tag (release) builds use neither of the new caches. See `BUILD-AND-RELEASE.md`.

## v1.0.0 (2026-11-30, stable)

First stable release: same code as `v1.0.0-rc.4`, tested end to end by the owner on real hardware (install over Apollo 0.4.6 keeping config and pairings; per-app display D3/D9; auto-update U1 rc.2→rc.3→rc.4; bad signature rejected U2; automatic rollback U4; update notification U7). U3 (no auto-install while streaming) was skipped by owner decision; it is covered by unit tests only. See the rc entries below for the full change list.

## v1.0.0-rc.4 (2026-11-30, pre-release, not human-tested)


### Fixed
- The "update ready" tray notification could be lost without a trace: Windows doesn't accept notifications while the
  screen is locked or a full-screen app runs, the tray library then drops them silently, and the updater tried only
  once. It now waits and retries until the notification can be sent, also across restarts, sends it only once the
  update is installable, counts a 3-day reminder only when sent, and logs every attempt. (This is the likely cause of
  the missing rc.3 notification; the rc.2 log can't prove it.) A host needs this build to benefit: updating *to* it
  still runs the older notification code.
- Upgrading an install in a custom folder (from upstream Apollo or an earlier apollo-lts, including silent
  auto-update) now stays in that folder. Before, a silent upgrade installed into the default folder and left the config
  behind; this predates apollo-lts. `/D=` still chooses another folder.

## v1.0.0-rc.3 (2026-11-30, pre-release, not human-tested)


### Added
- The built-in "Virtual Display" entry is listed in the web UI with a "Built-in" badge and can be edited (name, image,
  display overrides, scale factor, gamepad, session options, prep/state commands), so a separate app that only holds
  display overrides is no longer needed. A "Show to clients" switch hides it from client app lists (en + fr). See
  `FEATURE-per-app-display.md`.
- "Check for updates now": a "Check now" button on the home page update card (en + fr) and a "Check for updates" tray
  menu item. Rate-limited to one per 60 s. It also works with `auto_update = disabled`, which like `notify` only
  reports and never downloads or installs. New endpoint `POST /api/update/check`.
### Changed
- Support, bug report, release, license and notice links now point to apollo-lts: home/welcome page resource card (new
  "apollo-lts on GitHub", "Releases" and "Report a security issue" buttons; "Discussions" became "Issues / support"),
  the "Get support" URL in the log, and the project homepage in the build metadata. Upstream wiki links are labelled
  as such; other upstream documentation and credit links are unchanged (en + fr).
- The publisher shown by Windows (installed apps list, `sunshine.exe` file details) and in the log is now
  "apollo-lts (unofficial Apollo fork)", linking to this repo; builds are unofficial and unsigned. Copyright and
  license credit stays with the original authors. Product name, install directory, uninstall key, service and exe
  name are unchanged. The secondary registry key `HKLM\Software\<publisher>\Apollo` moves with the publisher name.

## v1.0.0-rc.2 (2026-11-30, pre-release, not human-tested)


### Added
- Per-app `revert-on-disconnect` (`true`/`false`) in `display-overrides`, with an app editor field (en + fr). It
  overrides the global `dd_config_revert_on_disconnect` for that app. Absent behaves as before. See
  `docs/lts/FEATURE-per-app-display.md` for the virtual-display limitation.
- **Silent auto-update** (`auto_update = enabled|notify|disabled`, default `enabled`; `update_channel = stable|rc`,
  default `stable`): the service checks this repo's releases daily, downloads and verifies signed updates (Ed25519,
  two embedded keys), and installs them at a safe moment (startup, or 30+ min idle with no stream) with automatic
  rollback if the new version doesn't come up healthy. "Update now" in the tray and on the web UI home page. See
  `docs/lts/FEATURE-auto-update.md`, DECISIONS #20–#29.
- Release pipeline: tags are signed in a `sign` job behind the `release` environment (owner approval) and published
  with `Apollo.exe.sig`; `scripts/lts/sign-release.sh` signs/verifies in CI and offline (key rotation).
- Weekly advisory watch (`advisory-watch.yml`): opens an issue for each upstream security advisory that is not yet
  tracked.
- Weekly scheduled Windows build; a failure opens or updates the issue "Scheduled build failing".

### Changed
- Installer keeps only the newest 5 `config-backup-*` folders (DECISIONS #28).
- Security tracker: added four 2024 Sunshine advisories that were missing (jqph-8cp5-g874, r3rw-mx4q-7vfp,
  v8gw-jw28-v55m, 6rg7-7m3w-w5wc). All fixes are already in Apollo (verified in code); no code change.
- French web UI: translated the strings the fork introduced or relies on (pairing request selection on the PIN page,
  a missing label in the per-app display section) and reworded a few in the per-app section and update notice.

## v1.0.0-rc.1 (2026-11-29, pre-release, not human-tested)

### Added
- Fork documentation (`CLAUDE.md`, `docs/lts/`).
- GitHub Actions workflow `build-windows.yml`: MSYS2 UCRT64 build, NSIS installer + ZIP artifacts, draft release on
  `v*` tags (`-rc.N` tags publish as pre-releases).
- Own version line: `v1.0.0-rc.N` (untested by a human) → `v1.0.0` (owner-tested).
- **Per-app display device overrides** (`display-overrides` in `apps.json`, editor section in the web UI, en + fr):
  each app can override `configuration-option`, `resolution-option`, `manual-resolution`, `refresh-rate-option`,
  `manual-refresh-rate`, `hdr-option`. Absent overrides behave exactly as before. Invalid values are logged and
  ignored. See `docs/lts/FEATURE-per-app-display.md`.
- Virtual-display apps whose override deactivates the other displays restore the physical monitors explicitly when
  the session ends (and after a crash/service restart), instead of relying on Windows (DECISIONS #10, #11).

- CI builds and runs the unit tests (`test_sunshine`); four stale upstream test groups are excluded, see
  `BUILD-AND-RELEASE.md`.

### Fixed
- `src/nvhttp.cpp`: `clientpairingsecret()` used the pairing session after erasing it (use-after-free) and could
  erase `end()` (undefined behavior) on successful pairing.
- `tests/unit/test_http_pairing.cpp`: updated to Apollo's `clientpairingsecret()` signature so tests compile.

### Changed
- Installer upgrade safety: backs up `config\` to `config-backup-<timestamp>\` before anything else, then runs the
  previous version's uninstaller silently (keeps config, credentials, SudoVDA, Virtual Gamepad). The uninstaller
  never deletes the install folder when run silently. (DECISIONS #16)
- Web UI update check uses this repo's releases; `1.0.0-rc.N` now sorts below `1.0.0`. (DECISIONS #17)

### Fixed (build only, needed for Windows CI on current MSYS2)
- `cmake/dependencies/Boost_Sunshine.cmake`: accept a newer system Boost (MSYS2 has 1.92) instead of `EXACT` 1.89.
- `src/crypto.cpp`: OpenSSL 4 const-correctness (ASN1 accessors, `const_cast` for `X509_NAME`).
- `src/video.cpp`: AMF `profile` option read a nonexistent `config_t::profile`; now always `"high"`.

### Security
- GHSA-26q2-58j6-qmvv (out-of-bounds heap write via malformed input packets) and GHSA-6w33-pjh7-p77c (Unicode input
  packet over-read): input packets are validated before queueing. Backport of Sunshine `1583e7c4`.
- GHSA-c428-87f8-rrv5 (unauthenticated crash via a short ENet control packet): packets shorter than the message type
  are dropped. Cherry-pick of Sunshine `82bccdf6`.
- GHSA-6jvv-jqr7-m6m3 (hardening; Apollo has no "disable client" feature): a client must present exactly its paired
  certificate, not one derived from it. Cert-chain rebuilds are serialized with TLS verification. Partial backport of
  Sunshine `4d768847`.
- GHSA-36ff-frg7-492f (pairing PIN applied to the wrong pending request): the PIN page now lists pending requests
  (device name and address) and the PIN applies only to the selected one; requests can be rejected and expire after
  5 minutes. Backport of Sunshine `ccf97e38`.
- `/api/quit` now requires the JSON content type like every other state-changing endpoint (closes an Apollo-only gap in
  the GHSA-39hj-fxvw-758m CSRF fix).

### Inherited from Apollo master (not in any Apollo release)
- Backport of GHSA-ph75-mgxh-mv57 / CVE-2026-32253 (critical: authentication bypass via improper client certificate
  validation).
- Community fixes merged upstream between 2025-08 and 2026-05 (AMD AMF/VAAPI rate control, Wayland timestamps, state
  file corruption fix, Boost hash update, and others).
