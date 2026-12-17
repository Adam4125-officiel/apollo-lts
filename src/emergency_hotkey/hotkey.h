/**
 * @file src/emergency_hotkey/hotkey.h
 * @brief apollo-lts: emergency stop hotkey on the host's physical keyboard (docs/lts/FEATURE-emergency-hotkey.md).
 */
#pragma once

namespace emergency_hotkey {
  /// Starts the hotkey if `emergency_hotkey` is enabled (Windows only; does nothing elsewhere or when disabled).
  void start();

  /// Stops the hotkey threads. Safe to call when start() did nothing.
  void stop();
}  // namespace emergency_hotkey
