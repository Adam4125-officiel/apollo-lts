# Feature spec: per-app display device overrides

Status: **implemented (PR #3), not yet owner-tested** (`TESTING.md` section D). Branch: `feat/per-app-display`.
See "Implementation notes" at the end for deviations and the open-question answers.

## Problem

In Apollo, the display device options (`dd_configuration_option`, `dd_resolution_option`, `dd_refresh_rate_option`,
`dd_hdr_option`, manual resolution/refresh) are **global**. Every app uses the same behavior. This makes it
impossible to have, for example:

- **Desktop:** stream the primary monitor as-is. Don't deactivate the second monitor, don't change resolution or
  refresh rate.
- **Virtual Desktop:** create a virtual display at the client's resolution and **deactivate all physical monitors**
  for the session, so only the virtual display exists.

With `dd_configuration_option = ensure_only_display` globally, Desktop also turns the second monitor off. With it
`disabled`, the virtual display session keeps the physical monitors on.

## Goal

Each app in `apps.json` may override any of the display device options. Absent overrides mean "use global", so
existing configs behave exactly as before.

## Data model (`apps.json`)

New optional object per app. Key names follow `apps.json` kebab-case, and values use the **same strings as
`sunshine.conf`** so the parser can be shared.

```json
{
  "name": "Virtual Desktop",
  "virtual-display": true,
  "display-overrides": {
    "configuration-option": "ensure_only_display",
    "resolution-option": "auto",
    "manual-resolution": "2560x1440",
    "refresh-rate-option": "auto",
    "manual-refresh-rate": "120",
    "hdr-option": "auto",
    "revert-on-disconnect": true
  }
}
```

| Key | Allowed values | Maps to |
|---|---|---|
| `configuration-option` | `disabled`, `verify_only`, `ensure_active`, `ensure_primary`, `ensure_only_display` | `config::video.dd.configuration_option` |
| `resolution-option` | `disabled`, `auto`, `manual` | `dd.resolution_option` |
| `manual-resolution` | `WxH` | `dd.manual_resolution` |
| `refresh-rate-option` | `disabled`, `auto`, `manual` | `dd.refresh_rate_option` |
| `manual-refresh-rate` | number, may be fractional | `dd.manual_refresh_rate` |
| `hdr-option` | `disabled`, `auto` | `dd.hdr_option` |
| `revert-on-disconnect` | JSON `true`, `false` (added in rc.2) | `dd.config_revert_on_disconnect` |

- Every key is optional. Missing key or `display-overrides` absent means use the global value.
- Invalid value: log a warning naming the app and key, ignore that one override, and keep loading the app.
  Never fail app loading.
- Not overridable per app (stay global): `config_revert_delay`, `mode_remapping`,
  workarounds. Mode remapping still applies to the effective options.

## Code changes (based on Apollo master, 2026-05)

Reference points in upstream code:

- `src/process.h`: `proc::ctx_t` holds per-app fields (`virtual_display`, `scale_factor`, ...).
- `src/process.cpp` `proc::parse()` (~L1353–1363) reads per-app keys with `app_node.value(...)`.
- `src/process.cpp` `proc_t::execute()` (~L236–349): creates the virtual display if needed, then calls
  `display_device::configure_display(config::video, *launch_session)` at ~L337 (Windows) and ~L347 (other).
- `src/process.cpp` ~L528: HDR handling reads `config::video.dd.hdr_option` directly.
- `src/display_device.cpp` `parse_configuration()` (~L848) builds a `SingleDisplayConfiguration` from a
  `config::video_t`. It already takes the config as a parameter, so it doesn't need changes.
- `src/display_device.cpp` `init()` (~L704): if the **global** option is `disabled`, it deletes the persistence
  file at startup. See open question 2.
- `src/confighttp.cpp` `saveApp()` → `proc::migrate_apps()`: check that unknown keys like `display-overrides`
  are kept when saving from the web UI.
- Web UI: `src_assets/common/assets/web/apps.html` (app editor) and
  `configs/tabs/audiovideo/DisplayDeviceOptions.vue` (global options; reuse labels and option lists).

Implementation plan:

1. **New files** `src/display_overrides.h/.cpp` (keeps the diff to upstream files small):
   - `struct dd_overrides_t` with `std::optional<>` for each key.
   - `dd_overrides_t parse_dd_overrides(const nlohmann::json&, std::string_view app_name)`. Reuse the existing
     string→enum mapping from `config.cpp` if it's accessible; otherwise factor it out minimally.
   - `config::video_t apply_dd_overrides(config::video_t base, const dd_overrides_t&)`, a pure function that's
     easy to unit test.
2. `proc::ctx_t`: add `dd_overrides_t dd_overrides;`. In `parse()`, fill it from `app_node["display-overrides"]`.
3. `proc_t::execute()`: after the virtual display block (which may rewrite `config::video.output_name`), compute
   `const auto effective_video = apply_dd_overrides(config::video, _app.dd_overrides);` and pass it to
   `configure_display` at both call sites. Log the effective options when any override is set.
4. HDR block (~L528): use the effective `hdr_option`. Store the effective config on `proc_t` if later code needs it.
5. Web UI: in the app editor, add a collapsible "Display settings (override global)" section. Each field defaults to
   "Use global (currently: X)". Add locale strings to `en.json` and `fr.json`; other locales fall back to English.
6. Unit tests in `tests/unit/`: parsing (valid, invalid, partial, absent) and `apply_dd_overrides` (each field,
   absent is a no-op).
7. Docs: update `docs/lts/CHANGELOG.md`, and add the new key to this spec's "Data model" if it changed.

## Built-in "Virtual Display" entry

`proc::parse()` synthesizes this entry (`VIRTUAL_DISPLAY_UUID`) when the virtual display driver is OK. Up to rc.2
it couldn't be configured, so users needed a second app to hold overrides. From rc.3 it is editable
(DECISIONS #30-#32). The logic is in `src/builtin_vdisplay.{h,cpp}`.

**Storage.** An optional `apps.json` entry with `"uuid": "8902CB19-674A-403D-A587-41B092E900BA"` holds the user's
settings. It is never loaded as a normal app (on any platform, even if the driver is down) and doesn't take an app
index, so other apps keep their IDs. Without it, the built-in entry behaves exactly like upstream. If there are
several, the first one counts.

| Key | Default | Notes |
|---|---|---|
| `name`, `image-path` | "Virtual Display", `virtual_desktop.png` | Empty = default. Changing either changes the numeric app ID (as for any app). |
| `display-overrides` | none | Includes `revert-on-disconnect`. |
| `scale-factor` | 100 | 20-200 |
| `gamepad` | "" (global) | |
| `terminate-on-pause`, `allow-client-commands`, `use-app-identity`, `per-client-app-identity` | `false` | |
| `prep-cmd`, `state-cmd` | none | |
| `exclude-global-prep-cmd`, `exclude-global-state-cmd` | **`true`** | Unlike normal apps: upstream runs no global command for this entry. |
| `hidden` | `false` | See below. Ignored on normal apps. |

Values with a wrong type or out of range are logged and ignored. `virtual-display` is always true, and the entry
never has a command, working directory, detached command or log file, whatever the file says.

**`hidden: true`** only removes the entry from the client app list (`/applist`). The entry still exists inside the
host. While it is running it is listed again, so clients can resume or quit it. It is **not** an access control:
a client with launch permission that knows the UUID or ID (a saved shortcut or `.art` file) can still launch it.

What was checked against the code (not run on Windows) for dependencies on the built-in entry:

| Path | Depends on the entry? |
|---|---|
| Client virtual display requests (`virtualDisplay=1`, per-client "always use virtual display") | No: a session flag that works with any app (`proc_t::execute`). |
| Headless mode, and no active display (`!allow_encoder_probing()`) | No: checked in `execute()` for any app. |
| Startup encoder probe | No: uses its own temporary display (`PROBE_DISPLAY_UUID`). |
| Remote Input and Terminate entries | No: own UUIDs. Their IDs don't change, because a hidden entry is still synthesized. |
| App order and legacy ordering | A hidden entry is skipped like Terminate is; the others keep their relative order. |
| Launch by UUID or ID, web UI play button, cover image | Use the internal app list, which still contains a hidden entry. |
| Enabling display device support for per-app overrides (`main.cpp`) | Reads every `apps.json` entry, including the stored one. |

No server code looks the entry up by UUID outside `parse()`. How a particular client app behaves when the entry is
missing from its list can't be checked here.

**Web UI and API.** `GET /api/apps` always lists the entry last (where clients see it), with `builtin: true`, when
the driver is OK or settings are stored. The app list shows a "Built-in" badge and a "Show to clients" switch
instead of Delete; the row can't be dragged and the editor only has the fields above. `POST /api/apps` keeps only
those keys for this UUID. `/api/apps/delete` removes the stored entry, which resets it to defaults. Reorder may move
the stored object inside the file, which has no effect.

**Rollback.** The stored entry always contains a `name` and `virtual-display: true`, so rc.2 loads it as an ordinary
virtual display app (shown next to its own built-in entry). It loses nothing, but ignores `hidden`.

## Interactions

- **Client-requested virtual display** (Artemis or Moonlight Desktop LTS option, or per-client "always use virtual display") on an app with
  overrides: the overrides still apply. Example: Desktop with `configuration-option: disabled` plus a client asking
  for a virtual display gives a virtual display with the physical monitors left on.
- **Headless mode** (`config::video.headless_mode`): unchanged; overrides apply on top.
- **Per-client display mode** (`display_mode` in `sunshine_state.json`): affects the requested mode, not the device
  options. No change.

## Open questions (resolve during implementation, record answers in DECISIONS.md)

1. **Physical monitors restored after a virtual session?** After `configure_display`, `execute()` calls
   `display_device::reset_persistence()` when a virtual display is used (~L341). The libdisplaydevice state needed to
   re-enable deactivated physical monitors is dropped, and the code relies on "Windows handles it" when the virtual
   display is removed. With `ensure_only_display` that might leave the physical monitors off after disconnect.
   **Must be tested on real hardware** (`TESTING.md` case D3). If it fails, either keep persistence when the
   effective option deactivates other displays, or restore the topology explicitly on terminate.
2. **Global `disabled` with a per-app override enabled.** `init()` deletes the persistence file when the global
   option is `disabled`, and the settings manager may behave differently. Confirm that a per-app override still
   applies **and reverts** when the global option is `disabled`.
3. **Async apply versus `reset_persistence()`.** `configure_display(SingleDisplayConfiguration)` schedules the apply
   on a retry scheduler, then `reset_persistence()` runs right after. Check the ordering, since this is upstream
   behavior that our feature exercises more.
4. Does `migrate_apps()` keep unknown nested objects? If not, add `display-overrides` to its handling.

## Owner's target configuration (example)

- Global (`sunshine.conf`): `dd_configuration_option = disabled`, resolution and refresh `disabled`. Desktop then
  touches nothing.
- App "Virtual Desktop": `"virtual-display": true`, `"display-overrides": {"configuration-option":
  "ensure_only_display"}`. The virtual display is created at the client's resolution, and the physical monitors are
  off for the session and restored afterwards.

## Per-app `revert-on-disconnect` (rc.2)

- Used in one place: `src/stream.cpp`, when the last session disconnects. The running app's effective value decides
  whether to revert. It is read before `pause()`, because `terminate_on_pause` apps are terminated there.
- Absent means the global `dd_config_revert_on_disconnect`, as before. With no app running, the display
  configuration is always reverted (upstream behavior).
- It does not affect quitting or terminating an app, which reverts as before. This includes `terminate_on_pause`
  apps, even with `false`.
- Strict parsing: only JSON booleans. Strings such as `"true"` or `"enabled"` are logged and ignored.
- It is not a display device option: on its own it doesn't change how the configuration is applied, kept or
  restored after a crash. **Limitation:** in a virtual-display session, Apollo drops the saved display state right
  after applying it, so there is nothing to revert on disconnect. The exception is the kept-persistence path
  (DECISIONS #10): the app overrides at least one display option and the effective option is
  `ensure_only_display`. So with `ensure_only_display` coming only from the global config, also set
  `configuration-option` on the app.

## Upstreaming

Keep the change self-contained so it can be offered to Apollo as a PR later (owner's decision).

## Implementation notes (2026-11-29)

Data model as specced, no new keys. Additional details:

- Empty strings mean "use global" (the web UI never writes them; it drops empty fields and drops the whole
  `display-overrides` object when nothing is set). `manual-refresh-rate` also accepts a JSON number. Unknown keys
  inside `display-overrides` are logged and ignored, and kept when saving from the web UI.
- Values are parsed strictly by `src/display_overrides.cpp` (own tables with the `sunshine.conf` strings): the
  `config.cpp` mappers silently turn unknown values into `disabled`, which would hide typos.
- The override section is shown on Windows only (display device options are Windows-only).

Deviations from the plan:

1. **Resume paths** (`nvhttp.cpp`, reconnecting to the running app) also use the effective config. Without this a
   reconnect would apply the global options. They also re-apply for a virtual-display session whose persistence was
   kept (DECISIONS #14).
2. **Open question 1 resolved in code** rather than left to the hardware test: for a virtual-display session where
   the app override makes the effective option `ensure_only_display`, persistence is kept and reverted synchronously
   before the virtual display is removed (DECISIONS #10). Without overrides the upstream path is unchanged, so the
   old global `ensure_only_display` + virtual display combination still relies on Windows, as in Apollo.
3. **Open question 2:** startup no longer deletes the persistence file when the global option is `disabled` but an
   app overrides `configuration-option` (DECISIONS #11).
4. Small additions to upstream files beyond the plan: `display_device::revert_configuration_now()` (synchronous
   revert), `proc_t::get_effective_video_config()`, `proc_t::dd_keep_persistence`.

Open questions 3 and 4: no change needed (DECISIONS #12, #13).

