# Roadmap

Update the status column in every PR that moves a phase forward.

| Phase | Goal | Done when | Status |
|---|---|---|---|
| 0. Bootstrap | Repo created with Apollo history, remotes, these docs, CLAUDE.md | Repo public, docs on `master` | done (2026-11-29) |
| 1. CI | Windows build workflow producing installer and portable zip from unmodified Apollo master (versioning: see BUILD-AND-RELEASE) | Green CI run with downloadable artifacts | done (PR #1, #2) |
| 1b. First owner test | Owner installs the phase 1 build over Apollo 0.4.6 and runs `TESTING.md` sections A and S | Checklist passed; this already ships the 2026-05 critical fix | superseded: owner tests v1.0.0-rc.1 instead |
| 2. Security backports | Port the 2026-09 advisories and confirm the older ones (`SECURITY-BACKPORTS.md`) | All rows `ported` or `n/a` with reasons | done (PR #4–#8), owner test pending |
| 3. Per-app display feature | Implement `FEATURE-per-app-display.md`, resolve its open questions | Unit tests green; owner passes `TESTING.md` section D | done (PR #3, #9 installer), owner test pending |
| 4. First release | `v1.0.0-rc.1` pre-release (CI-verified), then `v1.0.0` stable after the owner's end-to-end test | Stable published | `v1.0.0` stable published 2026-11-30 |
| 4b. rc.2 | Per-app `revert-on-disconnect`; French translations of fork strings | Merged and CI green; owner passes `TESTING.md` D8 | in progress (PRs open) |
| 4c. Auto-update | Silent signed auto-update per `FEATURE-auto-update.md` (owner-approved extension, DECISIONS #20), in `v1.0.0-rc.2` | Unit tests green; owner passes `TESTING.md` section U | implemented (`feat/auto-update`), owner test pending |
| 4d. rc.3 | Editable built-in "Virtual Display" entry | CI green; owner passes `TESTING.md` D9 | in progress (PR open) |
| 4e. rc.4 | Upgrade keeps a custom install folder; update notification is retried until shown | CI green; owner passes `TESTING.md` A14 and U7 | in progress (custom folder merged; notification PR open) |
| 5a. v1.0.1 | Upstream fixes without advisory (review 2026-12-12): duplicate-cert re-pairing, abandoned pairing sessions, `from_hex` bound, UDP endpoints | CI green; owner passes `TESTING.md` S1, S2, S5, S6, A4–A6 | `v1.0.1` stable published 2026-12-12 (signature verified); no manual owner test (DECISIONS #37) |
| 6a. Emergency hotkey | Physical-keyboard hotkey that ends the session (owner-approved extension, DECISIONS #38), for `v1.1.0-rc.1` | CI green; owner passes `TESTING.md` section H | `v1.1.0` stable published 2026-12-17; owner passed H |
| 6b. Audio default restore | Give back the default playback device the user had before a stream (DECISIONS #39), for `v1.1.0-rc.1` | CI green; owner passes `TESTING.md` section E | `v1.1.0` stable published 2026-12-17; owner passed E |
| 6c. Monitor list | Clients list the monitors and switch the stream to one (owner-approved extension, DECISIONS #40), with a web UI link to Moonlight Desktop LTS, for `v1.2.0-rc.1` | CI green; owner passes `TESTING.md` section M | `v1.2.0` stable published 2026-12-23; the owner reported it working |
| 5. Maintenance | Weekly automated advisory watch and scheduled build; backport as needed | Ongoing | automation in review (`ci/repo-automation`) |

Order of priority: 1 → 1b → 2 → 3. If phase 1 hits a long build fight, tell the owner rather than silently
expanding scope.

## Next (needs owner OK)

- v1.1 candidates: accept connections only from LAN + Tailscale; pairing-request notification; stream resolution cap.
- Exclude chosen apps (e.g. a voice chat) from the streamed audio. Owner parked it on 2026-12-17. Possible with
  Windows' process-loopback capture (excludes one process tree), but it replaces the capture path.

## Symptoms with unknown cause

- Stream audio cutting out for a few milliseconds, repeatedly, during a heavy game (owner, 2026-12-16; video fine,
  Desktop fine). No log yet: look for `Audio capture buffer overflow` and `Reinitializing audio capture`.
- Keep watching advisories (weekly workflow opens issues) and backport into `v1.0.x` patch releases.
