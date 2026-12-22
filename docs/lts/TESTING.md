# Manual test checklist (owner's Windows PC)

Claude can't run these. The owner runs them after installing a build. Record results in the PR or release notes,
without personal data.

**Reference setup:** Windows 11 Pro, NVIDIA GPU, 2 physical monitors (primary 2560x1440 at a high refresh rate,
plus a secondary), SudoVDA virtual display driver, Apollo 0.4.6 previously installed. Clients: Android phone
(Artemis/Moonlight), PCs (Moonlight), handheld.

## Before installing

- [ ] Another way to reach the PC is available (not only Apollo).
- [ ] `C:\Program Files\Apollo\config` copied to a backup folder.
- [ ] The official Apollo 0.4.6 installer is downloaded for rollback.

## A. Install & compatibility (every build)

- [ ] A1. Installer runs over the existing Apollo with no errors. `ApolloService` is running afterwards.
- [ ] A2. Web UI loads, the login works, and the version shows `1.x.y` (e.g. `1.0.0-rc.1`), not Apollo's `0.4.x`.
- [ ] A3. All apps are still listed, with settings intact.
- [ ] A4. Paired clients can still connect without re-pairing (test at least 2 devices).
- [ ] A5. Per-client permissions still behave the same (a restricted client is still restricted).
- [ ] A6. Desktop stream: video, audio, mouse/keyboard, gamepad work.
- [ ] A7. A game launches and streams; quitting from the client ends the session cleanly.
- [ ] A8. Built-in "Virtual Display" entry still works (virtual display created at client resolution, removed after).
- [ ] A9. Clipboard sync and server commands still work from Artemis or Moonlight Desktop LTS (if used).
- [ ] A11. Upgrade from Apollo 0.4.6: no uninstall prompts appear. Afterwards config, apps, pairings and credentials
  are intact (A3/A4), `C:\Program Files\Apollo\config-backup-<timestamp>\` exists with a full copy of `config\`
  (including `credentials\`), and it is not readable by a standard user. SudoVDA and Virtual Gamepad are still
  installed.
- [ ] A12. Web UI home page: on an `-rc` build with "notify pre-releases" on, a newer `-rc` is offered. Once a
  stable `1.0.0` exists, it is offered to `1.0.0-rc.N` installs. Links point to `Adam4125-officiel/apollo-lts`.
- [ ] A10. HDR client: the stream starts in HDR when requested, and the monitor's HDR state is restored afterwards.
- [ ] A13. After upgrading over the previous version, Windows "Installed apps" shows a **single** "Apollo"
  entry, publisher "apollo-lts (unofficial Apollo fork)"; `sunshine.exe` → Properties → Details names the fork as
  company and keeps the Apollo/Sunshine copyright credit. Config, pairings and the service are unchanged, and
  uninstall still works. If you had renamed the Start Menu folder during an earlier install, check it.
- [ ] A14. Custom folder. The build you upgrade **to** needs the fix: rc.4 or later (rc.3 doesn't have it). Run it on a
  spare PC or VM, **not** by moving your everyday install; have another way in and back up `config\`. Install Apollo 0.4.6 or rc.2 in a custom folder and configure something, then upgrade:
  - Interactive: the folder page already shows the custom folder.
  - Silent (`Apollo.exe /S`, from the same starting point): it stays in the custom folder with config and pairings,
    `config-backup-<timestamp>\` is created there, no `C:\Program Files\Apollo` appears, and the service runs from
    the custom folder.
  - `/S /D=<other folder>` (`/D=` last, no quotes) installs there instead; the old config stays in the old folder
    (expected: you chose another folder).

## S. Security build smoke tests

- [ ] S1. Pairing a new device with PIN works, and with OTP works.
- [ ] S2. Unpairing a device blocks it immediately, without restarting the service.
- [ ] S3. Text input from client (including emoji / non-Latin characters) works and doesn't crash the host.
- [ ] S4. After a long session (30+ min) the service is still running (no crash in the log).
- [ ] S5. (from v1.0.1) Pair a device that is already paired again (PIN or OTP). The web UI client list still shows
  it **once**. Unpair it: it is blocked immediately (as S2).
- [ ] S6. (from v1.0.1) Start an OTP pairing and enter a wrong OTP on the client, then retry right away with the correct
  one: it pairs without a 5-minute wait or an "already exists" error.

## D. Per-app display overrides (feature builds)

Set the global options to `disabled`, give Desktop no overrides, and create "Virtual Desktop" with
`virtual-display: true` and `configuration-option: ensure_only_display`.

- [ ] D1. Desktop: second monitor stays on; primary keeps its native resolution and refresh rate during the stream.
- [ ] D2. Virtual Desktop: both physical monitors turn off, and only the virtual display exists, at the client's
  resolution and refresh rate.
- [ ] D3. **After disconnecting from Virtual Desktop, both physical monitors come back** with the original layout,
  primary, resolution and refresh rate. Test a clean quit, a client crash or Wi-Fi drop, and a service restart
  during the session.
- [ ] D4. With the global options set back to the old values (`ensure_only_display`, auto), apps without overrides
  behave exactly as before.
- [ ] D5. An app with an invalid override value still launches, and the log shows a warning.
- [ ] D6. Editing an app in the web UI keeps its `display-overrides`, and the UI shows "Use global" for unset
  fields.
- [ ] D7. Disconnect without quitting (app keeps running), then reconnect: Desktop still leaves the second monitor
  alone; Virtual Desktop turns the physical monitors off again.
- [ ] D8. `revert-on-disconnect` (disconnect **without** quitting the app each time). "Global" below is
  `dd_config_revert_on_disconnect`. The web UI hides its checkbox while the global configuration option is
  `disabled`: change that option temporarily to reach it, or edit `sunshine.conf`.
  - Virtual Desktop (`configuration-option: ensure_only_display`) with it set to Disabled, global Enabled: the
    physical monitors stay off after disconnect. Reconnect works. Quitting the app brings them back.
  - Same app set to Enabled, global Disabled: the physical monitors come back on disconnect. Reconnecting turns
    them off again.
  - An app with no virtual display that changes the display (e.g. `ensure_only_display`): Enabled reverts on
    disconnect, Disabled doesn't, and "Use global" follows the global setting.
  - In the web UI, save each choice, reopen the editor, and check it is kept (`true`/`false` without quotes in
    `apps.json`; "Use global" removes the key).

- [ ] D9. Built-in entry (from rc.3). Before changing anything, clients show "Virtual Display" as before.
  - The web UI app list shows it last with a "Built-in" badge, a "Show to clients" switch and no Delete button. Its
    editor has no command, working directory or detached commands.
  - Open it and save without changes: nothing changes for clients, and no global prep command starts running.
  - Set `configuration-option: ensure_only_display` on it, launch it from a client, and repeat D2 and D3. The
    separate app you created only to hold overrides is no longer needed: delete it once this passes.
  - Rename it: clients show the new name once, with no duplicate. A shortcut saved by app ID may need re-adding.
  - Turn "Show to clients" off: it leaves the client app list (refresh the client); the other apps still launch.
    Remote Input and Terminate (if input-only mode is on) still work, and so does a client's "virtual display" option
    on another app. Launched from the web UI play button, it appears in the client list while running and can be
    resumed and quit. Turn the switch on again: it comes back with its settings.
  - Reorder other apps and save the order: it still works, and the built-in entry stays last.

## U. Auto-update (from `v1.0.0-rc.2`)

Hardware described generically; scrub logs before sharing them. Updater lines in the Apollo log start with
`Updater:`; the helper writes `%ProgramData%\apollo-lts\updates\helper.log`.

Test releases for U2/U4 must use an **rc-shaped tag above the installed version** (e.g. `v1.0.0-rc.90`): the updater
ignores any other tag shape, so a tag like `v1.0.0-test` would be ignored rather than rejected and prove nothing. Every
host on the `rc` channel sees these test releases, and the next real RC must be numbered above them. Delete them
afterwards.

- [ ] U1. With rc.2 installed, set `update_channel = rc` (web UI → General), restart Apollo. When rc.3 is published
  (owner approves the `sign` job), the host downloads it (log: "downloaded and verified"), shows the tray notification
  "apollo-lts 1.0.0-rc.3 is ready", and installs it at the next safe moment (startup or 30 min idle) or via
  "Update now" (tray menu, notification click, or the web UI button). Afterwards the web UI shows rc.3; config, apps
  and pairings are unchanged; a new `config-backup-*` exists and at most 5 are kept.
  The notification is only reliable on a host already **running** rc.4 or later (see U7): rc.2 and rc.3 can lose it,
  also while updating to rc.4, because the old code is the one running.
- [ ] U2. A release whose `Apollo.exe` or `Apollo.exe.sig` doesn't match (Claude prepares one on an rc-shaped test
  tag, see above; the owner approves it) is rejected: log "rejected: …", nothing installed, the current version keeps running.
- [ ] U3. While a client streams, nothing installs (wait past 30 min). Using "Update now" during a stream asks
  "A stream is active and will disconnect. Update anyway?" (tray: Yes/No dialog; web UI: confirm); "No" changes
  nothing. After the stream ends and the PC is left alone for 30+ min, the update installs.
- [ ] U4. Rollback: a deliberately broken test build (Claude prepares it on an rc-shaped test tag) is installed, fails the
  health check, and the previous version is reinstalled automatically within ~10 min; the broken version is listed in
  `bad-versions.txt` and is not retried; a newer good release still installs.
- [ ] U5. `auto_update = disabled`: no scheduled `Updater:` checks in the log (manual ones, U6, are separate), nothing
  downloaded. `auto_update = notify`: the
  web UI card shows "Update X available", nothing is downloaded or installed, no tray notification.
- [ ] U6. Manual check (wait a minute after starting Apollo).
  - Web UI home → "Check now": a spinner, then "up to date", "found, downloaded and verified" (only with
    `auto_update = enabled` and a newer release on your channel) or an error (try it offline). "Last check" updates.
  - Click again within 60 s: a "please wait" message, and no new check in the log.
  - Tray → "Check for updates" (after 60 s): a notification with the result. Clicking an "up to date" or error
    notification installs nothing.
  - With `notify`, then `disabled` (restart after each change), and a newer release published: both report "update X
    is available. It was not downloaded"; nothing is downloaded or installed. With `disabled`, the log shows no check
    until you ask for one.
  - The tray items "Open Apollo", the app stop entry, "Restart" and "Quit" still work, including after a stream.
    "Update now (X)" still appears when an update is pending.
- [ ] U7. Update notification is not lost. Needs a host **running** a build with this fix and a newer rc-shaped test
  release (Claude prepares it, you approve it, delete it afterwards; same rules as U2/U4). Keep another way in.
  - Start a full-screen game or lock the host's screen, then press "Check now" in the web UI from another device. The
    log shows `notification failed: update ready (…): … will retry` **once** (not every 30 s) and
    `tray menu item … set`. Nothing installs while the game runs.
  - Quit the game or unlock: within about 30 s the "ready" notification appears (and is in Windows' notification
    history), and the log shows `notification shown: update ready (…)`. (An idle host can install afterwards, as usual.)
  - Restart Apollo before installing: the menu item returns and the notification is **not** repeated. If you restart
    while it is still owed (screen locked), it appears after the restart.
  - On an unlocked desktop with a fresh pending update, it appears right away.

## H. Emergency stop hotkey (from `v1.1.0-rc.1`)

Web UI → General → enable "Emergency stop hotkey" (keep the default Ctrl+Alt+Shift+F12), save, restart Apollo. The log
shows `Emergency hotkey active: Ctrl+Alt+Shift+F12 (physical keyboard only)`. Keep another way in.

- [ ] H1. Start a virtual-display session (physical monitors turn off). On the **PC's keyboard** press
  Ctrl+Alt+Shift+F12: the client is disconnected as if you quit the app, the physical monitors come back in their
  previous layout, the virtual display is gone. The log shows `Emergency hotkey: ending the session`.
- [ ] H2. Press it again within 5 s: every monitor is on in Extend mode (log: `monitors set to extend`). Fix your layout
  in Windows Settings → Display afterwards if needed. A press more than 5 s later is a new first press (nothing
  happens without a session, apart from the log line).
- [ ] H3. From the **client**, during a Desktop or virtual-display session, press Ctrl+Alt+Shift+F12 (in Moonlight or
  Artemis, with keyboard capture so the keys reach the host): nothing happens, the session continues. Also hold
  Ctrl+Alt+Shift on the client and press F12 on the PC: nothing happens.
- [ ] H4. Typing on the PC's keyboard feels normal while Apollo runs with the hotkey enabled (no lag in a game or in
  a text editor). The combo itself is not received by the foreground app.
- [ ] H5. Lock the PC (Win+L), unlock it, then H1 again: still works. On the lock screen itself the hotkey does
  nothing (documented limit).
- [ ] H6. Set the combo to something invalid (e.g. `F12`), restart: the log says `invalid key combination` and the
  hotkey is off. With the option disabled (default), nothing is logged and the combo does nothing.
## E. Default audio device after a stream (from `v1.1.0-rc.1`)

Setup: "play audio on host" and `audio_sink` as you normally use them. Note your default playback device in Windows
(Settings → System → Sound) before each case. After each case, the log lines
`Default audio device to restore after the stream: …` (or `Default audio device now: …; will restore …`) and
`Restored default audio device: …` name the devices involved, and
`Default audio device fell back to the virtual sink after the stream; restored …` shows the post-stream guard acting.
If a case ends on the wrong device, send the log of that session (before restarting Apollo): these lines show whether
it went wrong at the start or at the end of the session.

- [ ] E1. Headphones **off** (monitor speakers are the default). Start a Desktop session, quit it from the client:
  the default is the monitor speakers again, **not** Steam Streaming Speakers. This was the original bug.
- [ ] E2. Same with a virtual-display session (physical monitors off during the stream).
- [ ] E3. Headphones **on** and default: start a session, quit it: the default is the headphones again.
- [ ] E4. Client with "play audio on host" off (audio only on the client): during the stream the default is Steam
  Streaming Speakers; after quitting, the previous default is back.
- [ ] E5. Disconnect instead of quitting (Desktop): same result as E1.
- [ ] E6. If Steam Streaming Speakers are the default **before** you connect (left over from an older version), after
  the session the default is your `audio_sink` device (if set) instead.
- [ ] E7. Within a minute after a stream, pick another real device yourself in Windows: Apollo leaves it alone.

## M. Monitor list and switch (API for clients)

Needs a client that supports `/actions/displays` (see `FEATURE-display-list.md`), a client with keyboard permission and
two or more monitors.

- [ ] M1. Desktop session: the client lists every monitor that is on, with the names shown in Windows Settings
  (System → Display → Advanced display), left to right, and marks the streamed one.
- [ ] M2. Switch to each monitor and back: the picture follows within a few seconds, the mark moves, and touch or absolute
  mouse lands in the right place. Repeat with monitors of different resolution, and with HDR on for only one.
- [ ] M3. Turn a monitor off in Windows while the client menu is open, then pick it: error, the stream continues.
- [ ] M4. Ctrl+Alt+Shift+F1, F2, F12 still work as before, also after a switch from the menu.
- [ ] M5. Virtual-display session with physical monitors on: "Virtual display" is listed; switch to a physical monitor and
  back, then quit: the virtual display is gone and the monitors are as before. With `ensure_only_display`: it is the only
  entry, and D3 still passes.
- [ ] M6. Remove the keyboard permission of the client: list and switch are refused. Give it back: they work.
- [ ] M7. Switch, disconnect, reconnect (same monitor), then quit and start again (default monitor).
- [ ] M8. Two clients: a switch moves both.
- [ ] M9. If a monitor is plugged into another graphics card (e.g. the motherboard): switch to it and note whether the
  stream survives; if not, that quitting the app from the client recovers.
- [ ] M10. Cursor option on, mouse in relative mode: after a switch the cursor is in the middle of the new monitor. Try a
  monitor left of or above the primary, one with a different scaling (e.g. 150%) and a rotated one. With the cursor
  already on the target it doesn't move. Option off, no mouse permission, or Ctrl+Alt+Shift+Fn: it stays.
- [ ] M11. A client that doesn't know the feature still connects and streams.

## Rollback

1. Run the official Apollo 0.4.6 installer.
2. If config was changed, stop `ApolloService`, restore the backup over `C:\Program Files\Apollo\config`, and start the
   service.
3. If monitors are stuck in a wrong layout, use the web UI Troubleshooting → reset display device persistence, then
   Windows Settings → Display.
