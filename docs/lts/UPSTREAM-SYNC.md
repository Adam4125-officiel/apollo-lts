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
