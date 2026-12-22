# apollo-lts

**An unofficial, narrowly scoped maintenance fork of [Apollo](https://github.com/ClassicOldSong/Apollo).**

Apollo is a Sunshine fork with a built-in virtual display and per-client controls, used with the
[Artemis](https://github.com/ClassicOldSong/moonlight-android) and Moonlight clients. For Windows PCs there is also
[Moonlight Desktop LTS](https://github.com/Adam4125-officiel/moonlight-desktop-lts/releases) (unofficial, by this fork's
owner). Apollo's last stable release (v0.4.6) was published in July 2025, and several Sunshine security fixes published
since then have not reached an Apollo release.

`apollo-lts` does two things on top of Apollo's latest source:

1. **Backports security fixes** from upstream Sunshine (tracked in
   [docs/lts/SECURITY-BACKPORTS.md](docs/lts/SECURITY-BACKPORTS.md)).
2. **Adds per-app display settings:** each app can override the global display device options (deactivate other
   displays, resolution, refresh rate, HDR). For example, "Desktop" can leave your monitors untouched while a
   virtual-display app turns physical monitors off. See
   [docs/lts/FEATURE-per-app-display.md](docs/lts/FEATURE-per-app-display.md).

Plus, approved by the owner: **silent auto-update**. The service installs signed updates from this repo's releases by
itself when nobody is streaming or using the PC, and rolls back if the new version doesn't start. Set
`auto_update = notify` or `disabled` (web UI → General) to opt out. See
[docs/lts/FEATURE-auto-update.md](docs/lts/FEATURE-auto-update.md).

Also owner-approved: an **emergency stop hotkey** (off by default). Pressing Ctrl+Alt+Shift+F12 on the PC's own
keyboard ends the running session, the same as quitting the app from the client, so the physical screens come back.
See [docs/lts/FEATURE-emergency-hotkey.md](docs/lts/FEATURE-emergency-hotkey.md).

Also owner-approved: clients can **list the host's monitors** by name and switch the stream to one of them. See
[docs/lts/FEATURE-display-list.md](docs/lts/FEATURE-display-list.md).

Nothing else. It does **not** track all of Sunshine and does not add unrelated features.

> [!IMPORTANT]
> This project is not affiliated with or endorsed by ClassicOldSong (Apollo) or the Sunshine maintainers.
> Builds have **no Authenticode signature** and are tested by a single person on a single Windows 11 setup. Use at your
> own risk. SmartScreen warns on manual installs and Microsoft Defender may flag the installer. (Updates are verified
> with this project's own Ed25519 signature before the service installs them.)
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

**What the installer does on upgrade** (from Apollo 0.4.6 or an earlier apollo-lts build):

- Before touching anything, it stops `ApolloService` and copies `config\` to `config-backup-<yyyyMMdd-HHmmss>\` in the
  install folder (readable by Administrators and SYSTEM only, since it contains your credentials). If the backup
  fails, the installer aborts, restarts the service and changes nothing. After a successful backup it keeps the newest
  5 of these folders and deletes older ones.
- It then runs the previous version's uninstaller **silently**. In silent mode all of its questions are answered
  "No", so `config\` (settings, apps, pairings, credentials), the SudoVDA driver and Virtual Gamepad are kept. The
  uninstaller only removes the program files it installed.
- Then it installs the new files and re-registers and starts the service.
- Our own uninstaller never deletes the install folder when run silently. Run interactively, it asks first (default
  "No").

**Updates** install themselves by default: the service installs signed releases from this repo when nobody is streaming
or using the PC. Set `auto_update = notify` or `disabled` to opt out; pre-releases are installed only with
`update_channel = rc`. The web UI home page also shows new releases with a download link.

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
