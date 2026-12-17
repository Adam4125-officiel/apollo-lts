# Feature: emergency stop hotkey

Owner-approved scope extension (DECISIONS #38), from `v1.1.0-rc.1`.

## Problem

A virtual-display session turns the physical monitors off. If the client is gone (phone dead, app crashed, network
lost) while the session keeps running, the person sitting at the PC has black screens and no way to end the session
without another device (web UI, tray menu on an invisible screen).

## Behavior

- Config: `emergency_hotkey = enabled|disabled` (default `disabled`: absent keys behave like upstream) and
  `emergency_hotkey_keys` (default `Ctrl+Alt+Shift+F12`). Web UI → General, Windows only. Changes apply after a restart
  of Apollo.
- **First press:** the same sequence as a client's "quit app" (`nvhttp` cancel): end the stream sessions, terminate the
  running app (undo commands, display revert, virtual display removal), then schedule the usual display revert.
- **Second press within 5 s:** `SetDisplayConfig(SDC_APPLY | SDC_TOPOLOGY_EXTEND)`, i.e. Win+P → Extend: every
  connected monitor on. For when the screens are still black after the first press. A third press starts over.
- The triggering key-down (and its auto-repeat and release) is swallowed, so the foreground app doesn't receive it.
- Every press is logged (`Emergency hotkey: ...`), as is the hook being active, or why it is off.

## Physical keyboard only

Apollo replays the client's keyboard with `SendInput`, so a `RegisterHotKey` hotkey would also fire from the stream.
Instead a `WH_KEYBOARD_LL` hook ignores every event flagged `LLKHF_INJECTED`, **for the whole chord**: injected
modifiers don't count as held, an injected key never triggers. Modifier state is tracked by the hook itself from
physical events only (`GetAsyncKeyState` includes keys held by the client). A modifier the hook believes is down but
the OS reports up (its release went to the lock screen) is forgotten before matching, so a stale Ctrl/Alt/Shift can't
turn a lone F12 into a trigger.

Consequence: keys sent by other software (AutoHotkey, remappers, Steam Input keyboard bindings) don't trigger either.

## Threads

- **Hook thread:** attaches to the `Default` desktop, installs the hook, blocks in `GetMessage()`. Windows calls the hook
  on this thread for every key on the desktop and waits for it; a slow hook delays all keyboard input and Windows
  removes hooks that exceed `LowLevelHooksTimeout`. So the hook only matches and queues. Not on the tray thread: that
  one polls every 50 ms, which would add up to 50 ms to every keystroke on the host.
- **Worker thread:** runs queued actions one at a time (stopping a session can take seconds).

Independent of the tray: works with `system_tray = disabled`.

## Limits

- Does not fire on the lock screen, the Ctrl+Alt+Del screen or a UAC prompt (secure desktop): the hook only sees input
  of the `Default` desktop. Unlock first; the hook keeps working after unlocking.
- Only the PC's own keyboard (see above).
- Windows only.

## Code

- `src/emergency_hotkey/combo.*`: parsing, chord matching, press classification (platform independent, unit tested in
  `tests/unit/test_emergency_hotkey.cpp`).
- `src/emergency_hotkey/hotkey.*`: Windows hook and worker threads; `start()`/`stop()` from `main.cpp`.
