# CLAUDE.md — apollo-lts

Rules for any Claude session working in this repository. Read this file fully before doing anything.
Then read `docs/lts/ROADMAP.md` to see what phase the project is in, and `docs/lts/DECISIONS.md` before
re-opening any question that looks settled.

## What this repo is

`apollo-lts` is an **unofficial, narrowly scoped maintenance fork** of
[ClassicOldSong/Apollo](https://github.com/ClassicOldSong/Apollo) (itself a fork of
[Sunshine](https://github.com/SunshineStream/Sunshine), formerly `LizardByte/Sunshine`).

It exists for exactly two reasons:

1. **Security:** backport Sunshine security fixes that Apollo has not shipped.
2. **One feature:** per-app display device overrides (see `docs/lts/FEATURE-per-app-display.md`).

Owner-approved extension (DECISIONS #20): **silent auto-update** so security fixes reach hosts nobody looks at
(see `docs/lts/FEATURE-auto-update.md`). Also owner-approved (DECISIONS #38): an **emergency stop hotkey**, off by
default (see `docs/lts/FEATURE-emergency-hotkey.md`), and a **monitor list** that lets clients pick which monitor is
streamed (DECISIONS #40, see `docs/lts/FEATURE-display-list.md`).

It is used as a **drop-in replacement** for Apollo 0.4.6 on Windows 11 hosts.

## Current state (keep this section current)

- **`v1.0.0` stable shipped 2026-11-30** (same code as `v1.0.0-rc.4`). Owner-tested end to end on real hardware:
  install over Apollo, per-app display (D3, D9), auto-update (U1), bad signature rejected (U2), rollback (U4),
  update notification (U7). U3 was skipped by owner decision. See `docs/lts/CHANGELOG.md` and `ROADMAP.md`.
- **`v1.0.1` stable shipped 2026-12-12** (same code as `v1.0.1-rc.1`): hardening from upstream fixes without an
  advisory (duplicate-cert re-pairing, abandoned pairing sessions, `from_hex` bound, UDP endpoints). Promoted without a
  manual hardware test by owner decision (DECISIONS #37); CI and code review only. Upstream review baseline for the
  next pass: 2026-12-12 / Sunshine `aa1510907`.
- Shipped on top of the original two goals: per-app display overrides (incl. per-app revert-on-disconnect), an editable
  and hideable built-in Virtual Display entry, signed silent auto-update with rollback and "check now", installer
  upgrade safety (config backup, keeps the install folder), French UI strings, apollo-lts links/publisher, weekly
  advisory watcher and scheduled build, ccache CI.
- **Auto-update makes every stable release reach every installed host within ~a day, unattended.** Treat each stable tag
  like a deployment to machines nobody watches.
- The owner's test host runs the **`rc` update channel** (gets RCs first); regular installs run **`stable`**.
- **`v1.1.0` stable shipped 2026-12-17** (same code as `v1.1.0-rc.1`): emergency stop hotkey (PR #24, DECISIONS #38,
  TESTING.md H) and the default-audio-device restore fix (PR #25, DECISIONS #39, TESTING.md E). The owner tested the
  rc on real hardware and reported both working. The fix is confirmed; its exact cause (start vs end of session) was
  not confirmed from a log, since both are covered.
- **`v1.2.0` stable shipped 2026-12-23** (same code as `v1.2.0-rc.1`): monitor list and switching for clients (PR #27, DECISIONS
  #40, `TESTING.md` M) and a web UI link to Moonlight Desktop LTS. The owner used it on real hardware with that client and
  reported it working; the single points of section M were not reported one by one.
- Next candidates (each needs the owner's OK): accept connections only from LAN + Tailscale (Sunshine's
  `bind_address`-style option), pairing-request notification, stream resolution cap. A separate future project
  is maintaining the Artemis Android client; not in this repo.

## Scope rules (the most important section)

- **Do not merge Sunshine wholesale.** No `git merge sunshine/master`, no large syncs. Apollo has diverged too far
  (own web UI, auth, virtual display, per-client permissions) and a full merge is explicitly out of scope.
- **Allowed changes:** (a) security backports, (b) the shipped features listed above, the monitor list for clients (owner-approved, DECISIONS #40),
  and fixes to them,
  (c) build/CI/packaging, (d) fixes for bugs found in testing, (e) docs.
- **Anything else** (new features, refactors, dependency bumps, UI changes, cleanups) needs the owner's explicit OK
  first. When in doubt, ask; don't expand scope.
- Keep diffs small and isolated so future security backports apply cleanly. Prefer new files over editing upstream
  files. When an upstream file must change, mark the change with a `// apollo-lts:` comment.

## Drop-in compatibility (must never break)

Do **not** change any of these, because the owner's existing config and pairings depend on them:

- Executable name `sunshine.exe`, Windows service name `ApolloService`, install dir `C:\Program Files\Apollo`.
- Config file names and locations (`config/sunshine.conf`, `config/apps.json`, `config/sunshine_state.json`,
  `config/display_device.state`, `config/credentials/`).
- Existing config keys and their meanings, and the `apps.json` schema. New keys may be **added**; absent new keys
  must behave exactly like upstream Apollo (one owner-approved exception: `auto_update` defaults to `enabled`,
  DECISIONS #20).
- **Migrations must be cumulative.** Auto-update may skip versions, so any config/state migration must work from
  every older version, never only from the previous one.
- The pairing/credential format.

The version string shown in the web UI and logs **should** follow the fork's own line (`1.0.0-rc.N` → `1.0.0`, see docs/lts/BUILD-AND-RELEASE.md) so the owner can tell it apart from Apollo `0.4.x`.

## Security backport rules

- Track every advisory in `docs/lts/SECURITY-BACKPORTS.md`, including ones judged "not applicable", with the reason.
- Port from the upstream fix commit: use `git cherry-pick -x <sha>` when it applies, otherwise port by hand and put
  `Backport-of: <upstream sha>` plus the GHSA id in the commit message.
- Before porting, confirm the vulnerable code path actually exists in Apollo. Apollo's code differs (pairing has OTP,
  web UI has its own login), so a fix may need adapting, or Apollo may need it in more places than Sunshine did.
- Never write "fixed" in the tracker unless the fix is merged **and** you listed what was verified (built, unit
  tests, reasoning about the code path). If something could not be verified, say so in the tracker.
- Do not publish exploit details, PoCs or step-by-step attack descriptions in commits, issues or docs. Link the
  public GHSA advisory instead.
- Security fixes are prioritized over feature work.

## The owner's Windows PC is off-limits

- This repo is developed on a Linux VM. The build runs on GitHub Actions (Windows runners). The result is tested
  on the owner's Windows PC.
- **Never** install, stop, restart or replace anything on the owner's PC yourself. Produce artifacts and a short
  test note (what to install, what to check, how to roll back); the owner runs it.
- Assume Apollo is the owner's remote-access path. Every test note must remind them to install builds only when
  they have another way in, and to back up `C:\Program Files\Apollo\config` first.

## Public repo hygiene

This repository is **public**. Never commit, paste or log:

- personal data: names, emails, hostnames, client/device names, usernames in file paths, IPs, tailnet names;
- secrets: tokens, certificates, `credentials/` content, `sunshine_state.json` content;
- the owner's app list or game paths.

Scrub logs before quoting them in issues/PRs. Test docs describe hardware generically ("2 physical monitors,
2560x1440 primary").

## Git & GitHub workflow

- Remotes: `origin` = this repo, `apollo` = ClassicOldSong/Apollo, `sunshine` = SunshineStream/Sunshine.
  **Never push to `apollo` or `sunshine`.** Never open PRs, issues or comments on upstream repos without the
  owner's explicit OK.
- Work on a branch per change (`sec/GHSA-xxxx`, `feat/per-app-display`, `ci/...`, `docs/...`) and open a PR into
  `master` in **this** repo so CI runs. Squash-merge is fine for features and must not be used for cherry-picks
  (keep the `-x` trailer).
- Conventional commit messages (`fix(security): ...`, `feat(display): ...`, `ci: ...`, `docs: ...`).
- **Merging:** the owner doesn't review code; the orchestrating Claude session reviews security-relevant diffs
  itself before merging. Stacked PRs: rebase-merge in order (fast-forward `master`), using a temporary
  `.git/info/attributes` with `docs/lts/*.md merge=union` for the docs that every PR touches. **Always scan for
  leftover conflict markers** (`git grep -nE "^(<<<<<<< |>>>>>>> |=======$)"`) before pushing: markers slipped into
  `ROADMAP.md` once. Rebased PRs show "closed" on GitHub: comment the merge SHA on them.
- Tags and releases: see "Release process" below.

## Release process

- **Versions:** `vX.Y.Z-rc.N` = pre-release (CI green, not human-tested) → `vX.Y.Z` = stable (owner-tested end to end).
  Patch = security/bug fixes, minor = features. Next line: `v1.2.1-rc.1` / `v1.3.0-rc.1`.
- **RC tags** may be created by Claude once the owner has asked for that release. **Stable tags require the owner's
  explicit OK after their test.** Tag right after merging: the tag build runs the full build and tests before sign
  and publish, so there's no need to wait for the `master` run. Tag builds deliberately use **no cache**.
- Every tag build stops at the `sign` job (GitHub environment `release`, owner = required reviewer). The owner
  clicks **Approve**, then `sign` and `publish` run. Never try to bypass or weaken this gate.
- **Signing keys:** the primary Ed25519 private key exists only as the `UPDATE_SIGNING_KEY` secret of the `release`
  environment. The recovery private key exists only in the owner's password manager. **Never generate, copy, print
  or store private signing keys** except in a rotation the owner asked for (procedure in `FEATURE-auto-update.md`).
- After publishing, verify independently: download `Apollo.exe` and `.sig`, rebuild the signed message
  (`apollo-lts-update-sig-v1` / `sha256=` / `version=` / `channel=`) and check it with `openssl pkeyutl -verify
  -rawin` against the public key in `src/update_pubkeys.h`. Then replace the auto-generated release notes with
  user-facing notes (`gh release edit --notes-file`).
- **Test releases** (for TESTING.md U2/U4): use an out-of-the-way RC number (e.g. `rc.91`, `rc.92`), build broken
  ones only from a throwaway `test/...` branch that is never merged, publish only after the owner's go-ahead, and delete
  the release, tag and branch right after the test. A bad-signature release is created with `gh release create`;
  cancel the tag build it triggers. Only `rc`-channel hosts can see pre-releases.

## Working setup notes (for orchestrating sessions)

- Long tasks run as Claude Code sessions on the dev VM in `screen` with `--remote-control` (the owner can watch
  from their phone), one git worktree per task, Sonnet plus `/advisor opus` for routine work, Opus for
  security-critical work. Agents write a short report file and never merge, tag or release.
- Long waits (CI, approvals) run **on the VM** (`nohup` scripts), not as background shells on the owner's PC: those
  get killed under memory pressure. Prefer `gh run view` polling loops over `gh run watch`, which can exit early.
- GitHub pauses scheduled workflows after 60 days without repo activity.
- Follow any commit/PR attribution trailers your harness tells you to use.

## Build & verification

- See `docs/lts/BUILD-AND-RELEASE.md`. The Windows build uses MSYS2 UCRT64 plus **official Node.js** (not the MSYS2
  `nodejs` package, which crashes with gcc-16's libstdc++).
- CI must be green before merging. Run the unit tests (`test_sunshine`) in CI where possible.
- You cannot test real streaming. Every PR description must list: what was verified, and what still needs the
  owner's manual test (refer to the checklist in `docs/lts/TESTING.md`).
- Do not mark a change done because it compiles.

## Docs must stay current

Every PR updates what it touches: `docs/lts/SECURITY-BACKPORTS.md`, `docs/lts/CHANGELOG.md`,
`docs/lts/ROADMAP.md` (phase status), and `docs/lts/DECISIONS.md` when a decision is made. Fork-specific docs live in
`docs/lts/` only; leave upstream `docs/` untouched to avoid merge conflicts.

## Talking to the owner

- Use English, be concise, give a recommendation instead of a survey of options.
- Ask before anything risky, irreversible or outward-facing (publishing releases, upstream contact, changing repo
  settings, deleting branches/tags).
- Report outcomes honestly: failed builds, skipped steps and unverified assumptions are stated plainly.
