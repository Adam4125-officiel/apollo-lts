# Roadmap

Update the status column in every PR that moves a phase forward.

| Phase | Goal | Done when | Status |
|---|---|---|---|
| 0. Bootstrap | Repo created with Apollo history, remotes, these docs, CLAUDE.md | Repo public, docs on `master` | done (2026-11-29) |
| 1. CI | Windows build workflow producing installer and portable zip from unmodified Apollo master (versioning: see BUILD-AND-RELEASE) | Green CI run with downloadable artifacts | CI green on PR #1 (merged); unit tests added to CI in PR #2 |
| 1b. First owner test | Owner installs the phase 1 build over Apollo 0.4.6 and runs `TESTING.md` sections A and S | Checklist passed; this already ships the 2026-05 critical fix | not started |
<<<<<<< HEAD
| 2. Security backports | Port the 2026-09 advisories and confirm the older ones (`SECURITY-BACKPORTS.md`) | All rows `ported` or `n/a` with reasons | in review: all 2026-09 advisories ported or n/a; PRs #4–#8 open (stacked on #2), awaiting merge and owner test |
| 3. Per-app display feature | Implement `FEATURE-per-app-display.md`, resolve its open questions | Unit tests green; owner passes `TESTING.md` section D | not started |
=======
| 2. Security backports | Port the 2026-09 advisories and confirm the older ones (`SECURITY-BACKPORTS.md`) | All rows `ported` or `n/a` with reasons | not started |
| 3. Per-app display feature | Implement `FEATURE-per-app-display.md`, resolve its open questions | Unit tests green; owner passes `TESTING.md` section D | implemented, PR #3 (CI incl. unit tests); awaiting owner test D1–D6 |
>>>>>>> 52f23717 (ci, docs: run unit tests with known upstream failures filtered; phase 3 docs)
| 4. First release | `v1.0.0-rc.1` pre-release (CI-verified), then `v1.0.0` stable after the owner's end-to-end test | Stable published | not started |
| 5. Maintenance | Monthly advisory check; backport as needed | Ongoing | — |

Order of priority: 1 → 1b → 2 → 3. If phase 1 hits a long build fight, tell the owner rather than silently
expanding scope.
