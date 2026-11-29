# apollo-lts

**An unofficial, narrowly scoped maintenance fork of [Apollo](https://github.com/ClassicOldSong/Apollo).**

Apollo is a Sunshine fork with a built-in virtual display and per-client controls, used with the
[Artemis](https://github.com/ClassicOldSong/moonlight-android) and Moonlight clients. Its last stable release
(v0.4.6) was published in July 2025, and several Sunshine security fixes published since then have not reached an
Apollo release.

`apollo-lts` does two things on top of Apollo's latest source:

1. **Backports security fixes** from upstream Sunshine (tracked in
   [docs/lts/SECURITY-BACKPORTS.md](docs/lts/SECURITY-BACKPORTS.md)).
2. **Adds per-app display settings:** each app can override the global display device options (deactivate other
   displays, resolution, refresh rate, HDR). For example, "Desktop" can leave your monitors untouched while a
   virtual-display app turns physical monitors off. See
   [docs/lts/FEATURE-per-app-display.md](docs/lts/FEATURE-per-app-display.md).

Nothing else. It does **not** track all of Sunshine and does not add unrelated features.

> [!IMPORTANT]
> This project is not affiliated with or endorsed by ClassicOldSong (Apollo) or the Sunshine maintainers.
> Builds are **unsigned** and tested by a single person on a single Windows 11 setup. Use at your own risk.
> If you want upstream behavior, use [Apollo](https://github.com/ClassicOldSong/Apollo) or
> [Sunshine](https://github.com/SunshineStream/Sunshine).

## Status

See [docs/lts/ROADMAP.md](docs/lts/ROADMAP.md) for the current phase and
[docs/lts/CHANGELOG.md](docs/lts/CHANGELOG.md) for what changed in each build.

## Install (Windows)

`apollo-lts` is a **drop-in replacement** for Apollo: same install folder (`C:\Program Files\Apollo`), same service
(`ApolloService`), same config files. Your settings, apps and paired devices carry over.

1. Back up `C:\Program Files\Apollo\config` somewhere safe.
2. Make sure you have another way to reach the PC if you normally connect through Apollo.
3. Download the installer from this repo's Releases (or a CI artifact) and run it over your existing Apollo.
4. Check the web UI shows a `1.x` version (Apollo is `0.4.x`). `-rc` builds are pre-releases not yet tested by a human; plain versions are tested end to end.

**Rollback:** reinstall the official Apollo installer (v0.4.6) and restore your config backup if needed.

## Building

Builds run on GitHub Actions (Windows runners, MSYS2 UCRT64). See
[docs/lts/BUILD-AND-RELEASE.md](docs/lts/BUILD-AND-RELEASE.md). Upstream build docs are in
[docs/building.md](docs/building.md).

## Reporting security issues

Please use GitHub's private vulnerability reporting on this repository, not public issues. If the issue also affects
upstream Apollo or Sunshine, report it to them as well.

## Credits & license

All credit for Apollo goes to [ClassicOldSong](https://github.com/ClassicOldSong) and its contributors, and for
Sunshine to the [Sunshine](https://github.com/SunshineStream/Sunshine) maintainers and contributors.
Licensed under the GNU GPL v3, same as upstream. See [LICENSE](LICENSE) and [NOTICE](NOTICE).
The original Apollo README is preserved in [docs/lts/UPSTREAM-README.md](docs/lts/UPSTREAM-README.md).
