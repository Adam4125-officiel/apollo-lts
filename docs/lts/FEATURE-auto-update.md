# Feature spec: silent auto-update

Status: **implemented for `v1.0.0-rc.2`** (branch `feat/auto-update`), CI-verified, **not yet tested on hardware**
(owner tests U1–U5 in `TESTING.md`). Owner-approved scope extension (2026-11-29): see DECISIONS.md #20.
The requirements below are the owner-approved spec; "Implementation" at the end records how they were met and the
decisions taken (DECISIONS.md #20–#29).

## Why

The owner and the friends who use apollo-lts configure it once and never open the web UI again. A notification banner
won't get anyone patched. Security fixes only help if they install themselves.

## Requirements

1. **Built into the service** (`sunshine.exe` / `ApolloService`). No scheduled task, nothing for users to open.
2. **Config** (`sunshine.conf`, also shown in the web UI):
   - `auto_update = enabled | notify | disabled` (default `enabled`). `notify` only shows the web UI banner.
   - `update_channel = stable | rc` (default `stable`). Pre-releases are installed only on the `rc` channel.
3. **Check:** about every 24 h, with random jitter of ±2 h, plus once ~10 min after service start. Uses the GitHub releases API for
   `Adam4125-officiel/apollo-lts` (the repo is a build-time constant), unauthenticated. Handles rate limits and
   offline machines quietly.
4. **Version compare:** semver with pre-release ordering (`1.0.0-rc.2 < 1.0.0 < 1.0.1`). Never downgrade, except via
   rollback (below).
5. **Signature verification (mandatory):**
   - Ed25519. The public keys are embedded at build time (`src/update_pubkeys.h`, committed). Verify with OpenSSL
     (already linked; `EVP_PKEY_ED25519`).
   - Release assets: `Apollo.exe` (installer) and `Apollo.exe.sig` (detached signature over the installer's bytes),
     plus `SHA256SUMS.txt`.
   - The signed message includes the version string and channel (e.g. sign `SHA256(installer) || "1.0.1" ||
     "stable"`) so an old signed installer can't be replayed as a newer version, and an RC can't pass as stable.
     The exact format is in "Implementation → Signed message" below.
   - Any failure (missing signature, bad signature, version mismatch, hash mismatch) → don't install, log a warning,
     retry next cycle.
6. **When to download / install** (owner decision 2026-11-29: "next safe moment", not a fixed night window, since
   gaming PCs are often off at night):
   - **Download + verify** as soon as a new release is seen (background, any time). Nothing is installed yet.
   - **Install at the first safe moment**, whichever comes first:
     a. **Startup:** within ~3 min after the service starts (real boot or service restart), if no client has connected.
        Note: with Windows Fast Startup a normal "Shut down" doesn't restart services, so startup alone isn't enough.
     b. **Idle:** no stream, no app running, and **no local keyboard/mouse input for 30+ min**. Get the input-idle time
        from the user session (the service runs in session 0: use Apollo's existing user-session helper or
        WTS APIs; `GetLastInputInfo` must run in the interactive session).
   - **Never** install while a client is streaming or the local user is active (the installer may reinstall
     SudoVDA → display flicker). A client connecting during the pre-install countdown cancels it until the next safe
     moment.
6a. **"Update now" prompt** (owner request 2026-11-29):
   - As soon as an update is downloaded **and verified**, show a tray notification: "apollo-lts X.Y.Z is ready.
     Click to update now." Clicking it installs immediately (same install path: backup → silent install → restart).
   - Persistent tray menu item "Update now (X.Y.Z)" while an update is pending, plus an "Update now" button on the web UI
     home page.
   - If a client is streaming when "Update now" is used, ask for confirmation first ("A stream is active and will
     disconnect. Update anyway?"). From the tray: a Yes/No dialog in the user session. From the web UI: a confirm dialog.
   - Ignoring the notification is fine: the automatic "next safe moment" install (item 6) still applies.
   - The tray library (`third-party/tray`) supports balloon notifications with a click callback, not action buttons.
     Click = update now, dismiss = later. Use real toast action buttons only if it can be done cleanly (e.g. WinRT
     toast via cppwinrt, which the build already has). Not required.
   - Notifications must appear in the interactive user session (the tray runs there), not session 0.
6b. **Superseded or stale pending updates:**
   - Always target the **newest eligible** release. If a newer one appears while one is pending, delete the pending
     download and fetch and verify the newer one. Versions may be skipped: installers are full packages.
   - Right before installing, re-check that the pending version is still the newest eligible one and **re-verify** its
     signature and hash from disk.
   - Versions marked bad (rolled back) are skipped, but don't block newer releases.
   - **Dev rule this creates:** config/state migrations must be cumulative (work from any older version), never only
     from N-1. Recorded in CLAUDE.md.
   - Pending for 3+ days: show a tray notification ("Apollo update ready, installs on next restart or when you step
     away"). Never force-install while the user is active or streaming.
7. **Install:**
   - Download to a protected dir (`%ProgramData%\apollo-lts\updates\`, SYSTEM/Admins only).
   - Keep the **current** version's installer in that dir as the rollback copy, and keep the last 2 versions.
   - Back up `config/` (phase 3b mechanism).
   - Launch the installer silently (`/S`) **detached** from the service (it will stop and replace the service), e.g.
     via a small helper process or `CreateProcess` with `DETACHED_PROCESS` plus breakaway from the service job object.
8. **Health check and rollback:**
   - After the update, the new service writes "update applied, version X" to a marker file on first successful start.
   - A watchdog (the helper process, or the scheduled one-shot it registers) checks within ~5 min that
     `ApolloService` is running and the web UI port answers. If not, it reinstalls the previous installer silently
     and marks version X as bad (never retried automatically).
9. **Logging:** every step goes to the normal Apollo log (`Updater:` prefix). The web UI home page shows the last check,
   the last result and the auto-update state.
10. **Fail-safe defaults:** any unexpected error leaves the current install untouched.

## Signing & release pipeline

- Generate an Ed25519 key pair once. The private key goes into a GitHub Actions secret `UPDATE_SIGNING_KEY`, scoped to a
  GitHub **environment** `release` that has the owner as **required reviewer**. So every release waits for the owner's
  "Approve" click before the signing job can read the key.
- The owner keeps an offline backup of the private key in a password manager. Claude must hand it over and then delete
  every copy from the VM.
- Release flow: tag `vX.Y.Z[-rc.N]` → build job (no secrets) → `sign` job (environment `release`, waits for
  approval) signs the installer with the version and channel → publish job uploads the installer, `.sig` and
  `SHA256SUMS.txt`. rc tags → pre-release; plain tags → stable.
- **Two trusted keys** embedded in every build: the **primary** (private half in the GitHub secret, used for every
  release) and a **recovery** key (private half held **only** by the owner, offline in their password manager, never on
  the VM after hand-off and never in GitHub). The updater accepts a release signed by either key.
- Key rotation: a release signed by either trusted key may ship a new trusted key set. Lost or leaked primary → the owner
  signs one rotation release with the recovery key (Claude provides a local signing script/instructions), and installs
  switch over automatically. Only if **both** keys are lost do users reinstall manually once.
- The owner never needs a key for normal releases, only the "Approve" click.
- Repo hardening (owner to enable): 2FA/passkey on the account; tag protection or ruleset so only the owner can create
  `v*` tags.

## Threat model (honest limits)

- **Protects against:** tampered or swapped release assets, compromised download path, a malicious PR or workflow
  shipping a release without the owner's approval, replaying old versions, RCs reaching the stable channel.
- **Does not protect against:** full takeover of the owner's GitHub account (an attacker could approve a release),
  or the owner approving a bad release. Mitigations: account 2FA, and the owner tests RCs before tagging stable.
- Unsigned (no Authenticode). Silent install by the service is unaffected by SmartScreen, but Defender may flag it.
  Note this in the README.

## Testing (owner, added to TESTING.md as section U)

- U1. rc.2 installed; set `update_channel = rc`; publish rc.3 (approve), and the host updates itself overnight, keeping
  config and pairings.
- U2. A tampered or unsigned asset is rejected (Claude provides a test release on a throwaway tag, owner approves).
- U3. Updates don't install while streaming; they install once idle.
- U4. Rollback: a deliberately broken test build triggers automatic reinstall of the previous version.
- U5. `auto_update = disabled` → no update; `notify` → banner only.
- U6. Manual "Check now" (web UI and tray).

## Implementation

### Code

All updater code is in new files; upstream files only get small hooks marked `// apollo-lts:`.

| File | What |
|---|---|
| `src/update_pubkeys.h` | The two trusted Ed25519 public keys (primary, recovery), raw 32 bytes as hex. |
| `src/updater/version.*` | SemVer parse/compare; strict release-tag parser (`vX.Y.Z` or `vX.Y.Z-rc.N` only). |
| `src/updater/signature.*` | Signed-message builder, `.sig` parser, Ed25519 verify (OpenSSL EVP), SHA-256, `SHA256SUMS.txt` lookup. |
| `src/updater/policy.*` | Pure decisions: release selection, superseding, safe moments, countdown, 3-day reminder, check jitter. |
| `src/updater/http.*` | libcurl client: https only (redirects too), size caps, timeouts, cancellable on shutdown. |
| `src/updater/platform.*` | Windows: protected updates dir, input idle time, "busy" state, helper launch, Yes/No dialog. |
| `src/updater/helper_script.h` | The detached PowerShell helper (install → health check → rollback). |
| `src/updater/updater.*` | The background thread (state machine), web/tray entry points. |
| Hooks | `main.cpp` (start/stop), `config.*` (2 keys), `confighttp.cpp` (`GET /api/update`, `POST /api/update/check`, `POST /api/update/install`), `system_tray.*` (menu item, notifications), web UI (home card, General tab), CMake source list. |
| Tests | `tests/unit/test_updater.cpp` (pure logic), `scripts/lts/test-sign-release.sh` (signing script, CI job `sign-selftest`). |

### Signed message

The signature covers these exact ASCII bytes (every line ends with `\n`, no trailing spaces):

```
apollo-lts-update-sig-v1
sha256=<64 lowercase hex chars: SHA-256 of Apollo.exe>
version=<X.Y.Z or X.Y.Z-rc.N, without the leading v>
channel=<stable|rc>
```

- `channel` is `rc` if and only if the version has `-rc.N`. The signer refuses a mismatch; the verifier derives the
  channel from the tag, never from GitHub's "pre-release" flag (which isn't signed).
- Pure Ed25519 (no pre-hash). `Apollo.exe.sig` = the 64-byte signature as 128 lowercase hex chars + `\n`.
- The verifier rebuilds the message from the SHA-256 it computed itself, the version parsed from `tag_name`
  (strict regex), and the derived channel, then accepts if **either** trusted key verifies it
  (`EVP_DigestVerify(...) == 1` only). The installer must also match `SHA256SUMS.txt`.
- A test vector made with `scripts/lts/sign-release.sh` (throwaway key, private half destroyed) is checked by both
  the C++ unit tests and the script self-test, so the two implementations can't drift apart.

### Runtime behavior

- **Files:** `%ProgramData%\apollo-lts\updates\` (both directories get a protected DACL: SYSTEM + Administrators only;
  if either exists and is owned by anyone else, or is a reparse point, the updater refuses to run). Contents:
  `Apollo-<ver>.exe` + `.sig` (pending, rollback copy of the running version, previous version), `state.json`,
  `bad-versions.txt`, `applied.txt` (health marker), `update-helper.ps1`, `helper.log`, `helper-result.txt`.
  File names are built only from strictly validated versions.
- **Check:** 10 min after start, then every 24 h ± 2 h. `GET /repos/Adam4125-officiel/apollo-lts/releases`,
  unauthenticated; failures (offline, rate limit) are logged at info level and retried next cycle.
- **Eligible release:** not a draft, strict tag, newer than the running version, allowed on the channel, not in
  `bad-versions.txt`, with exactly one each of `Apollo.exe`, `Apollo.exe.sig`, `SHA256SUMS.txt`, all under
  `https://github.com/Adam4125-officiel/apollo-lts/releases/download/`, sizes within caps (installer ≤ 200 MB).
- **Download + verify** right away (enabled mode only); `.part` file renamed only after the hash and signature pass.
  Then the tray shows "apollo-lts X is ready. Click to update now." and the "Update now (X)" menu item.
- **Rollback copy:** before anything is installed, the updater downloads and verifies the release of the **running**
  version (found in the release list, or by `GET /releases/tags/v<version>` if it is older than the first page). No verified rollback copy → no automatic install (DECISIONS #22). So dev/CI builds
  (`1.0.0-dev.0-g…`) only report updates, never install them.
- **Safe moment** (`policy.cpp`): never while a stream is active or an app runs. Startup window: a countdown may start
  45–120 s after start if no client connected since start (at most 2 tries). Idle: 30+ min without local
  keyboard/mouse input (`GetLastInputInfo`, from `sunshine.exe`, which runs in the console session) and Windows not
  reporting a full-screen D3D app/presentation mode/busy (`SHQueryUserNotificationState`). Then a 60 s countdown;
  any input, stream or app start cancels it.
- **Right before installing:** re-check the releases API. Newer eligible release → fetch and verify it instead
  (automatic: install at the next safe moment; "Update now": install the newer one). API unreachable → install the
  already verified pending update anyway (DECISIONS #24). Then re-verify hash + signature of both installers from
  disk.
- **Install:** write `update-helper.ps1`, start
  `%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass -File …`
  with `CREATE_BREAKAWAY_FROM_JOB` (the service's job kills its children when the service stops). The helper checks
  both SHA-256s again, deletes `applied.txt`, runs `Apollo.exe /S` (the installer backs up `config/` itself, keeping
  the newest 5 backups), then waits up to 5 min for `ApolloService` running + `applied.txt` = new version + the web UI
  port accepting TCP connections. Failure → append the version to `bad-versions.txt`, reinstall the rollback copy
  silently, wait for it to be healthy. An installer that runs longer than 15 min is killed and counts as a failure;
  on every outcome other than success the helper starts `ApolloService` as a last resort if it isn't running. If the installer itself aborts and the old version comes back healthy, nothing
  is marked bad; the service retries, and marks the version bad after 2 failed attempts (DECISIONS #25).
- **Health marker:** every start writes its version to `applied.txt` after 30 s (only if the updates dir exists).
- **"Update now":** tray notification click or menu item, or the web UI button (`POST /api/update/install`,
  content-type and auth checked like other POSTs). If a stream is active: web UI `confirm()` / tray Yes/No dialog in
  the console session (`WTSSendMessageW`, 2 min timeout = No). The request carries no version or path.
- **Tray click guard:** the tray library keeps the last notification callback, so the update callback only installs if
  the update balloon is still the current one (clicks on later "Client connected"-style balloons are ignored).
- **Offline install:** if the pre-install re-check fails, the pending update is still dropped when it no longer fits
  the channel (e.g. switched from `rc` to `stable`) or is in `bad-versions.txt`.
- **Reminder:** a pending update waiting 3+ days shows "Apollo update ready, installs on next restart or when you step
  away" (then every 3 days), counted from when the user was first told.
- **Notification delivery** (owner test finding 2026-11-30: no "ready" notification for rc.3): the tray library
  silently drops a notification unless `SHQueryUserNotificationState` says Windows accepts one right now (not while
  the screen is locked, a full-screen app or game runs, and so on). So the updater checks that itself. The "ready"
  notification is **owed** from the moment the update is installable (installer and rollback copy verified) and
  retried every loop iteration (at most 30 s apart) until it can be sent; `ready_shown` in `state.json` keeps this
  across restarts (absent = owed). A reminder counts only once sent. Log lines: `Updater: notification shown: …`,
  `Updater: notification failed: …: <reason>; will retry` (only when the reason changes) and
  `Updater: tray menu item … set` / `not set: <reason>`. Results of tray-started checks are logged too, not retried.
- **Modes:** `disabled` = no scheduled check (only the health marker; manual checks below still work); `notify` = check
  and show "Update X available" in the web UI card, no download; `enabled` = everything above. Changing them needs a
  restart (like other settings).
- **Manual check** (owner request 2026-11-30): "Check now" on the web UI home card (`POST /api/update/check`,
  content-type and auth checked like other POSTs; the body is ignored) and "Check for updates" in the tray menu. It
  runs the scheduled check cycle on the updater thread and returns immediately; the UI polls `GET /api/update` until
  `checking` is false and reads `check_outcome` (`up_to_date`, `ready`, `available`, `error`). The mode still
  applies: only `enabled` downloads and verifies (installing then follows the usual rules, so an idle host may install
  it at the next safe moment); `notify` and `disabled` only report and never download or install. In `disabled` mode the
  first manual check sets up the updates directory and, like `notify`, drops any previously downloaded pending update.
  At most one manual check per 60 s, shared by web and tray (GitHub allows 60 unauthenticated requests per hour per IP,
  and one check can use more than one). Refused while an install is running. A request made in the first 30 s waits for
  the health marker; a request during a pre-install countdown cancels the countdown. Only checks started from the tray
  show a result notification.
- **Logs:** every line starts with `Updater:`; the helper writes `helper.log` in the updates dir.

### Release pipeline

`build-windows.yml`, on a `v*` tag: `build` (no secrets) → `sign` (environment `release`; waits for the owner's
approval; checks the artifact against `SHA256SUMS.txt`; signs with `scripts/lts/sign-release.sh`, refusing unless the
secret's public key equals the primary key in `src/update_pubkeys.h` of the tagged commit) → `publish` (verifies the
signature again, creates the release; `-rc` tags → pre-release). `sign-selftest` runs on every event with throwaway
keys. Non-tag runs skip `sign`/`publish` and never touch the environment.

### Signing offline / key rotation (owner)

Needs Git Bash (or any bash) with **OpenSSL ≥ 3.0** (`openssl version`; Git for Windows ships OpenSSL 3.x, but check).

Sign a downloaded installer with a key from the password manager, without leaving the key on disk:

```bash
# paste the PEM, then Ctrl-D
scripts/lts/sign-release.sh sign --key - --installer Apollo.exe --version 1.2.0 \
  --expect-pubkey 81bbe7885b6fa50dc0f2ceb673ebc9c8d1b9a9ac6539365dca5b78dcffd81272 --out Apollo.exe.sig
scripts/lts/sign-release.sh verify --pubkey 81bbe7885b6fa50dc0f2ceb673ebc9c8d1b9a9ac6539365dca5b78dcffd81272 \
  --installer Apollo.exe --version 1.2.0 --sig Apollo.exe.sig
```

**Rotation** (primary key lost or leaked, or retired):

1. Create a new primary key pair (`openssl genpkey -algorithm ed25519 -out new.pem`; public hex:
   `scripts/lts/sign-release.sh pubkey --key new.pem`). Store the private key in the password manager.
2. PR: put the new public key in `UPDATE_PUBKEY_PRIMARY_HEX` (keep the recovery key unless it is also replaced). Merge.
3. Replace the `UPDATE_SIGNING_KEY` secret of the `release` environment with the new private key. Delete `new.pem`.
4. Tag the rotation release. Installed hosts don't trust the new key yet, so this one release must be signed with a key
   they **do** trust: **Reject** the `sign` job in the approval prompt (nothing is published), download the build
   artifact (`gh run download <run-id> -n apollo-lts-windows`), sign `Apollo.exe` offline with the recovery key (or
   the old primary, if it was only retired) as above, and publish by hand:
   `gh release create vX.Y.Z --prerelease Apollo.exe Apollo.zip SHA256SUMS.txt Apollo.exe.sig` (drop `--prerelease`
   for a stable tag).
5. Hosts install it and from then on trust the new key set; later releases use the normal CI flow.

If both keys are lost, hosts must be updated by hand once (install a build with new keys).

### Not verified / known limits

- Nothing here ran on Windows outside CI unit tests: the service thread, ACLs, `GetLastInputInfo` from the
  service-launched process, the helper, the tray dialog and the rollback are code-reviewed only until the owner runs U1–U5.
- Gamepad-only input doesn't reset the idle timer. The full-screen check covers most games; a windowed game played
  only with a controller could still look idle after 30 min.
- A rollback runs the previous installer with only `/S`. If that version predates the custom-folder fix (rc.2 or
  earlier, or an rc.3 built without it), a host installed in a custom folder lands in the default folder on that
- "notification shown" means it was sent while Windows accepted notifications. The tray library ignores the result of
  `Shell_NotifyIcon`, so delivery isn't confirmed. Windows may still suppress it by its own settings, and another
  Apollo notification can replace it. A notification replaced or missed on screen is only repeated by the reminder.
- A rollback runs the previous installer with only `/S`. If that version predates the custom-folder fix (rc.3 or
  earlier), a host installed in a custom folder lands in the default folder on that
  rollback. Default-folder installs aren't affected.
- "notification shown" means it was sent while Windows accepted notifications. The tray library ignores the result of
  `Shell_NotifyIcon`, so delivery isn't confirmed. Windows may still suppress it by its own settings, and another
  Apollo notification can replace it. A notification replaced or missed on screen is only repeated by the reminder.
- `notify` mode relies on the web UI card; there is no tray notification for it.
- The helper is PowerShell run as SYSTEM: an `AllSigned` machine policy would block it and Defender might flag it.
  Both fail safe (nothing installed), but then updates stop until resolved.
