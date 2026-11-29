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
(see `docs/lts/FEATURE-auto-update.md`).

It is used as a **drop-in replacement** for an installed Apollo 0.4.6 on one Windows 11 PC.

## Scope rules (the most important section)

- **Do not merge Sunshine wholesale.** No `git merge sunshine/master`, no large syncs. Apollo has diverged too far
  (own web UI, auth, virtual display, per-client permissions) and a full merge is explicitly out of scope.
- **Allowed changes:** (a) security backports, (b) the per-app display feature, (c) build/CI/packaging needed to
  produce Windows artifacts, (d) fixes for bugs that block the above, (e) docs.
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
- **Tags and GitHub releases require the owner's OK.** Pre-release builds as CI artifacts are fine.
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
