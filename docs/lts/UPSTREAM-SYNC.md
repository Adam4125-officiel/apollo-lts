# Upstream sync procedure

We **don't** merge upstream wholesale. We pick specific commits.

## Remotes

```bash
git remote add apollo   https://github.com/ClassicOldSong/Apollo.git
git remote add sunshine https://github.com/SunshineStream/Sunshine.git   # formerly LizardByte/Sunshine (redirects)
git fetch apollo --tags
git fetch sunshine --tags
```

Never push to `apollo` or `sunshine`.

## When Apollo publishes new commits

Apollo is quiet but not dead (community PRs merged until 2026-05). Check `git log master..apollo/master` monthly.

- Security fixes: take them (cherry-pick `-x`) and add a row in `SECURITY-BACKPORTS.md`.
- Bug fixes that matter on Windows: list them in a PR and ask the owner before taking them.
- If Apollo resumes active development and ships a release with the fixes we carry, reassess whether this fork is
  still needed (record in `DECISIONS.md`).

## Watching for new advisories

Automated by `.github/workflows/advisory-watch.yml` (Mondays 05:17 UTC, or run it by hand with
`gh workflow run advisory-watch.yml`).

- It lists the published GitHub advisories of `SunshineStream/Sunshine` and `ClassicOldSong/Apollo`.
- It opens one issue (label `security`) for each GHSA id that appears neither in `SECURITY-BACKPORTS.md` nor in
  the title or body of any open or closed issue. Closing an issue therefore does not make it come back.
- The issue holds metadata only. Read the advisory itself at the link.
- Limits: only repository advisories of those two repos are seen. A security fix released without an advisory,
  or an advisory for a dependency, is not detected, and neither are later edits to a known advisory. Still check
  upstream release notes now and then.
- GitHub disables scheduled workflows in a public repo after 60 days without repository activity. If that
  happens, re-enable the workflow in the Actions tab (this also affects the weekly build).

## When Sunshine publishes a security advisory

1. Add a row to `SECURITY-BACKPORTS.md` (status `todo`).
2. Find the fix commits: the release notes link the GHSA; search `git log sunshine/master --grep=<GHSA or keyword>`.
   The fix may be squashed into a larger "security" commit or tagged `Merge commit from fork`.
3. Check whether the vulnerable code exists in our tree (paths may differ; Sunshine has refactored pairing and input).
4. Branch `sec/<GHSA-id>`, then `git cherry-pick -x <sha>`. If that conflicts badly, port by hand with a
   `Backport-of:` trailer.
5. Add or adapt the upstream regression test if one exists.
6. PR → CI green → merge → update tracker → note in `CHANGELOG.md` → release when the owner agrees.

## Known divergence hot spots (expect conflicts here)

- `src/nvhttp.cpp`: pairing (Apollo adds OTP and per-client permissions).
- `src/confighttp.cpp`: web API and auth (Apollo login, CSRF differences).
- `src/input.cpp`, `src/platform/windows/input.cpp`: Sunshine moved to libvirtualhid in v2026.906. Ports from
  there will be manual.
- `src/process.cpp`: Apollo virtual display logic.
- Web UI (`src_assets/common/assets/web/`): Sunshine rewrote its UI. Never port UI changes wholesale.
