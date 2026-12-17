/**
 * @file src/emergency_hotkey/hotkey.cpp
 * @brief apollo-lts: emergency stop hotkey on the host's physical keyboard (docs/lts/FEATURE-emergency-hotkey.md).
 *
 * Two threads:
 * - the hook thread owns a WH_KEYBOARD_LL hook and blocks in GetMessage(). Windows calls the hook for every key
 *   on the desktop and waits for it, so it only matches the key and queues the action: it must never block.
 * - the worker runs the queued actions one after the other (stopping a session can take seconds).
 */
// standard includes
#include <chrono>
#include <condition_variable>
#include <deque>
#include <future>
#include <mutex>
#include <optional>
#include <thread>

// local includes
#include "combo.h"
#include "hotkey.h"
#include "src/config.h"
#include "src/logging.h"

#ifdef _WIN32
  // platform includes
  #include <windows.h>

  // local includes
  #include "src/display_device.h"
  #include "src/process.h"
  #include "src/rtsp.h"
#endif

using namespace std::literals;

namespace emergency_hotkey {
#ifdef _WIN32
  namespace {
    std::mutex queue_mutex;
    std::condition_variable queue_cv;
    std::deque<action_e> queue;
    bool worker_should_exit = false;
    std::thread worker_thread;

    std::thread hook_thread;
    DWORD hook_thread_id = 0;
    HHOOK hook = nullptr;

    // Only touched by the hook thread (the hook procedure runs on it).
    std::optional<matcher_t> matcher;
    press_tracker_t press_tracker;

    void run_action(action_e action) {
      switch (action) {
        case action_e::stop_session:
          BOOST_LOG(warning) << "Emergency hotkey: ending the session (same as quitting the app from the client)"sv;
          // Same sequence as a client's "quit app" (nvhttp cancel).
          rtsp_stream::terminate_sessions();
          if (proc::proc.running() > 0) {
            proc::proc.terminate();
          }
          display_device::revert_configuration();
          BOOST_LOG(info) << "Emergency hotkey: session ended. Press again within "sv << second_press_window.count()
                          << " s if the screens are still off"sv;
          break;
        case action_e::force_extend:
          {
            BOOST_LOG(warning) << "Emergency hotkey: second press, turning every monitor on (extend)"sv;
            const LONG result = SetDisplayConfig(0, nullptr, 0, nullptr, SDC_APPLY | SDC_TOPOLOGY_EXTEND);
            if (result == ERROR_SUCCESS) {
              BOOST_LOG(info) << "Emergency hotkey: monitors set to extend"sv;
            } else {
              BOOST_LOG(error) << "Emergency hotkey: SetDisplayConfig(extend) failed: "sv << result;
            }
            break;
          }
      }
    }

    void worker_main() {
      std::unique_lock lock {queue_mutex};
      while (true) {
        queue_cv.wait(lock, [] {
          return worker_should_exit || !queue.empty();
        });
        if (worker_should_exit) {
          return;
        }
        const auto action = queue.front();
        queue.pop_front();
        lock.unlock();
        try {
          run_action(action);
        } catch (const std::exception &e) {
          BOOST_LOG(error) << "Emergency hotkey: action failed: "sv << e.what();
        }
        lock.lock();
      }
    }

    LRESULT CALLBACK hook_proc(int code, WPARAM wparam, LPARAM lparam) {
      if (code == HC_ACTION && matcher) {
        const auto *event = reinterpret_cast<const KBDLLHOOKSTRUCT *>(lparam);
        const bool down = wparam == WM_KEYDOWN || wparam == WM_SYSKEYDOWN;
        const bool injected = (event->flags & LLKHF_INJECTED) != 0;
        if (event->vkCode < 256) {
          switch (matcher->on_event(static_cast<std::uint8_t>(event->vkCode), down, injected)) {
            case verdict_e::trigger:
              {
                const auto action = press_tracker.on_press(std::chrono::steady_clock::now());
                {
                  std::lock_guard lock {queue_mutex};
                  queue.push_back(action);
                }
                queue_cv.notify_one();
                return 1;
              }
            case verdict_e::swallow:
              return 1;
            case verdict_e::pass:
              break;
          }
        }
      }
      return CallNextHookEx(nullptr, code, wparam, lparam);
    }

    void hook_main(combo_t combo) {
      // The hook only sees input of the desktop this thread is on. Attach to the user's desktop explicitly: the
      // service may start us while the lock screen (another desktop) has the input.
      if (HDESK desktop = OpenDesktopW(L"Default", DF_ALLOWOTHERACCOUNTHOOK, FALSE, GENERIC_ALL)) {
        if (!SetThreadDesktop(desktop)) {
          BOOST_LOG(warning) << "Emergency hotkey: SetThreadDesktop failed: "sv << GetLastError();
        }
        // The thread keeps the desktop in use; the handle itself is not needed any more.
        CloseDesktop(desktop);
      } else {
        BOOST_LOG(warning) << "Emergency hotkey: OpenDesktop(Default) failed: "sv << GetLastError();
      }

      matcher.emplace(combo, [](std::uint8_t vk_code) {
        return (GetAsyncKeyState(vk_code) & 0x8000) != 0;
      });

      hook = SetWindowsHookExW(WH_KEYBOARD_LL, hook_proc, GetModuleHandleW(nullptr), 0);
      if (!hook) {
        BOOST_LOG(error) << "Emergency hotkey: SetWindowsHookEx failed: "sv << GetLastError() << ". The hotkey is off"sv;
        return;
      }
      BOOST_LOG(info) << "Emergency hotkey active: "sv << to_string(combo) << " (physical keyboard only)"sv;

      MSG msg;
      while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
      }

      UnhookWindowsHookEx(hook);
      hook = nullptr;
    }
  }  // namespace

  void start() {
    if (!config::sunshine.emergency_hotkey) {
      return;
    }
    const auto combo = parse_combo(config::sunshine.emergency_hotkey_keys);
    if (!combo) {
      BOOST_LOG(error) << "Emergency hotkey: invalid key combination \""sv << config::sunshine.emergency_hotkey_keys
                       << "\". The hotkey is off"sv;
      return;
    }

    {
      std::lock_guard lock {queue_mutex};
      worker_should_exit = false;
      queue.clear();
    }
    worker_thread = std::thread(worker_main);

    // stop() posts WM_QUIT to the hook thread: wait until the thread has its id published and a message queue.
    std::promise<DWORD> id_promise;
    auto id_future = id_promise.get_future();
    hook_thread = std::thread([combo = *combo, &id_promise]() {
      MSG msg;
      PeekMessageW(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);  // creates the thread's message queue
      id_promise.set_value(GetCurrentThreadId());
      hook_main(combo);
    });
    hook_thread_id = id_future.get();
  }

  void stop() {
    if (hook_thread.joinable()) {
      // Fails harmlessly if the thread already ended (hook not installed).
      PostThreadMessageW(hook_thread_id, WM_QUIT, 0, 0);
      hook_thread.join();
    }
    if (worker_thread.joinable()) {
      {
        std::lock_guard lock {queue_mutex};
        worker_should_exit = true;
      }
      queue_cv.notify_one();
      worker_thread.join();
    }
  }
#else
  void start() {
  }

  void stop() {
  }
#endif
}  // namespace emergency_hotkey
