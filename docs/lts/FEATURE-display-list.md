# Feature: list the monitors and switch the stream to one of them

Owner-approved scope extension (DECISIONS #40).

## Problem

Ctrl+Alt+Shift+F1..F13 from a client switches the stream to another monitor by index. The client can't know how many
monitors there are, what they are called, or which one is being streamed.

## Detecting support

`GET /serverinfo` over **HTTPS** (paired client) contains `<DisplaySwitchCapable>true</DisplaySwitchCapable>`. Hosts
without the feature don't send the element. It is a host capability: whether this client may use it is a matter of
permissions (below). Older clients ignore the element.

## API

HTTPS port, paired client certificate, like `/actions/clipboard`. Replies are JSON (`application/json`, UTF-8).
Ignore fields you don't know.

### `GET /actions/displays`

`200`:

```json
{
  "displays": [
    {
      "id": "{aaaaaaaa-0000-0000-0000-000000000001}",
      "number": 1,
      "name": "LG ULTRAGEAR",
      "label": "LG ULTRAGEAR (1)",
      "virtual": false,
      "primary": true,
      "capturing": true,
      "x": 0,
      "y": 0,
      "width": 2560,
      "height": 1440
    }
  ]
}
```

| Field | Meaning |
|---|---|
| `id` | Opaque string that identifies the monitor (the same id as `output_name` in `sunshine.conf`). It doesn't change when other monitors come and go. The only value to send back. |
| `number` | Position in this list, from 1. Changes when monitors come and go. |
| `name` | The name Windows reports for the monitor (from its EDID), unmodified. **Empty** when Windows has none. |
| `label` | What to show in a menu. Never empty; see below. |
| `virtual` | It is an Apollo virtual display (SudoVDA). |
| `primary` | It is the Windows primary monitor. |
| `capturing` | It is the monitor being streamed. All `false` while capture is starting. Two can be `true` if Windows mirrors them. |
| `x`, `y` | Top-left corner on the Windows desktop, in pixels. The primary is at 0,0; can be negative. |
| `width`, `height` | Current desktop resolution. |

**Names.** `label` is, in this order:

1. `Virtual display` for a virtual display. Its `name` is usually the name of the client (or app) it was created for.
2. `name`, if Windows has one.
3. `Display <number>` otherwise. Expected for internal laptop panels and for generic monitors or adapters without an
   EDID name.

When several monitors would get the same label in case 1 or 2, each gets its number: `LG ULTRAGEAR (1)`,
`LG ULTRAGEAR (3)`. A client that translates its menu can build its own text from `name`, `virtual` and `number`,
and `x`/`y` allow "left"/"right".

**Order.** Left to right, then top to bottom (`x`, then `y`, then `id`). It depends only on the layout in Windows'
display settings: the same layout always gives the same order, whichever monitor is streamed.

**F1..F13 use a different order**: the one in which Windows enumerates the graphics cards and their outputs, without
monitors that can't be captured. The two often match but nothing guarantees it. Don't send shortcuts based on `number`.

Only monitors that are turned on in Windows are listed. The list may be empty if Windows can't be queried.

### `POST /actions/displays?id=<id>[&centerCursor=1]`

Percent-encode the id (`{` = `%7B`, `}` = `%7D`). No body.

`202` `{"id": "<id>"}`: the capture was told to switch. It is not done yet: `capturing` in the list says which
monitor is really streamed. The picture freezes for a moment during the switch (duration not measured), as with the
shortcut. If the monitor disappears or can't be captured, the stream stays on (or returns to) the previous one.
Requests aren't queued: the latest one (shortcut or API) wins.

**`centerCursor=1`** (optional) also puts the host's mouse cursor in the middle of the new monitor. Otherwise, with
relative mouse input, it stays on the previous monitor, where the user can't see it. Any other value, or none, leaves
the cursor alone, and so does the shortcut. All hosts with `DisplaySwitchCapable` support it.

- It needs the **mouse input** permission and the host's `mouse` setting on. Without them the monitor is still switched
  and the reply is the same; the cursor just stays.
- It happens only once the requested monitor is really being captured. If the stream stayed on another one, the
  cursor isn't touched.
- A cursor that is already on the new monitor isn't moved.
- If it can't be moved (lock screen, a game that holds the cursor), the switch isn't affected.

Asking for the monitor already streamed is accepted and restarts the capture, so avoid it.

### Errors

`{"error": "<code>", "message": "<English text>"}`. Nothing is switched.

| Status | `error` | When |
|---|---|---|
| 401 | `permission_denied` | The client lacks keyboard input or view/launch permission, or the host has keyboard input turned off. |
| 403 | `not_streaming` | This client has no session right now. |
| 400 | `missing_id` | POST without `id`. |
| 404 | `unknown_display` | No active monitor has this id. Fetch the list again. |
| 409 | `not_capturing` | No monitor is being captured (stream still starting, or input-only). |

A host without the feature answers with a 404 that isn't JSON, or closes the connection.

## Permission

Both calls need exactly what the shortcut needs: the **keyboard input** permission, the host's `keyboard` setting on,
and a session. A view/launch permission is required too, as for the clipboard (sessions without it are disconnected
anyway). No other existing permission fits: `view` alone would let view-only clients switch, which they can't do today,
and `server_cmd` is about running commands. The list needs the same permission, since it is only useful for switching
and tells what monitors the host has.

## Behavior

- **Same effect as the shortcut**, only the target is chosen differently. Windows' display settings are never changed
  (no monitor is turned on or off, no mode or HDR change), so there is nothing new to restore after the stream.
- **Several clients:** they share one capture, so a switch moves all of them, as with the shortcut.
- **Virtual display session:** the virtual display is in the list. If the physical monitors are on, switching to them
  and back works, and the virtual display is still removed when the session ends. With `ensure_only_display` it is the
  only entry. The list shows virtual displays in other sessions too.
- **Per-app display settings** still apply to the monitor they were applied to at the start, not to the one
  switched to.
- **After a reconnect** to the running app the last monitor is kept. Quitting the app resets it. Same as the shortcut.
- **Resolution:** the stream keeps the resolution the client asked for. A monitor with another aspect ratio gets black
  bars.
- **HDR:** re-evaluated for the new monitor, and the client gets the usual HDR mode message.
- **Touch, pen and absolute mouse** are mapped to the new monitor. With **relative** mouse the pointer stays where it
  was, possibly on the previous monitor, unless the request had `centerCursor=1`.

## Known limits

- **Monitors on another graphics card** (e.g. a laptop panel on the integrated GPU while encoding on the dedicated
  one): if the encoder can't work with that card, the stream ends. Reconnecting may fail the same way until the app
  is quit from the client. The shortcut does the same today, but the list makes it easier to pick such a monitor.
- A listed monitor may still not be capturable; the stream then stays where it was.

## Code

- `src/display_switch.*`: permission check, request handling, JSON, id resolution (unit tested in
  `tests/unit/test_display_switch.cpp`), plus the requested id and the captured display name, behind one mutex.
- `src/nvhttp.cpp`: endpoint and `/serverinfo` field.
- `src/input.cpp` `center_cursor()`: runs on the input thread after the new display is open. It uses the same
  `touch_port` (from `make_port()`) and `platf::abs_mouse()` as absolute mouse input, so negative desktop coordinates, DPI
  scaling and rotation are handled in one place.
- `src/video.cpp`: the capture thread publishes the display it opened. A request raises the existing
  `mail::switch_display` event with `-1`; the capture thread then enumerates the displays as before and looks the id up
  in that new list. Indexes from the shortcut are clamped as before.
- The list comes from `display_device::enumerate_devices()` (a Windows display configuration query). It doesn't open
  the displays, unlike the enumeration in the capture thread, so it doesn't disturb a running capture.
