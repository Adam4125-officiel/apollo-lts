/**
 * @file src/display_switch.cpp
 * @brief apollo-lts: list the host's monitors and switch the stream to one of them (docs/lts/FEATURE-display-list.md).
 */
// header include
#include "display_switch.h"

// standard includes
#include <algorithm>
#include <cmath>
#include <mutex>
#include <string_view>
#include <tuple>

// local includes
#include "globals.h"
#include "input.h"
#include "logging.h"

#ifdef _WIN32
  #include "platform/windows/misc.h"
#endif

using namespace std::literals;

namespace display_switch {
  namespace {
    std::mutex state_mutex;
    std::string capturing_name;  // guarded by state_mutex
    std::string requested_id;  // guarded by state_mutex
    bool requested_cursor = false;  // guarded by state_mutex
    std::string cursor_display;  // guarded by state_mutex: move the cursor once this display is captured

    // Only active monitors can be captured. Inactive ones have no display name and no info.
    bool is_active(const display_device::EnumeratedDevice &device) {
      return !device.m_display_name.empty() && device.m_info;
    }

    // SudoVDA reports the EDID id SMKD1CE.
    bool is_virtual(const display_device::EnumeratedDevice &device) {
      return device.m_edid && device.m_edid->m_manufacturer_id == "SMK"sv && device.m_edid->m_product_code == "D1CE"sv;
    }

    // Label before numbering. Empty if Windows has no name for the monitor.
    std::string base_label(const display_device::EnumeratedDevice &device) {
      if (is_virtual(device)) {
        return "Virtual display";
      }
      return device.m_friendly_name.find_first_not_of(" \t\r\n"sv) == std::string::npos ? std::string {} : device.m_friendly_name;
    }

    // Escapes everything JSON requires. Invalid UTF-8 is replaced instead of throwing.
    std::string dump(const nlohmann::json &json) {
      return json.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    }

    reply_t make_error(SimpleWeb::StatusCode code, const char *id, const char *message) {
      return {code, dump({{"error", id}, {"message", message}})};
    }
  }  // namespace

  bool allowed(crypto::PERM perm, bool keyboard_enabled) {
    return keyboard_enabled && !!(perm & crypto::PERM::_allow_view) && !!(perm & crypto::PERM::input_kbd);
  }

  std::string list_json(display_device::EnumeratedDeviceList devices, const std::string &capturing) {
    std::erase_if(devices, [](const auto &device) {
      return !is_active(device);
    });
    std::sort(devices.begin(), devices.end(), [](const auto &a, const auto &b) {
      const auto &pa = a.m_info->m_origin_point;
      const auto &pb = b.m_info->m_origin_point;
      return std::tie(pa.m_x, pa.m_y, a.m_device_id) < std::tie(pb.m_x, pb.m_y, b.m_device_id);
    });

    auto list = nlohmann::json::array();
    for (const auto &device : devices) {
      const auto number = list.size() + 1;
      auto label = base_label(device);
      if (label.empty()) {
        label = "Display " + std::to_string(number);
      } else if (std::count_if(devices.begin(), devices.end(), [&label](const auto &other) {
                   return base_label(other) == label;
                 }) > 1) {
        label += " (" + std::to_string(number) + ")";
      }

      list.push_back({
        {"id", device.m_device_id},
        {"number", number},
        {"name", device.m_friendly_name},
        {"label", label},
        {"virtual", is_virtual(device)},
        {"primary", device.m_info->m_primary},
        {"capturing", !capturing.empty() && device.m_display_name == capturing},
        {"x", device.m_info->m_origin_point.m_x},
        {"y", device.m_info->m_origin_point.m_y},
        {"width", device.m_info->m_resolution.m_width},
        {"height", device.m_info->m_resolution.m_height},
      });
    }
    return dump({{"displays", list}});
  }

  reply_t handle(
    const request_t &request,
    const std::string &capturing,
    const std::function<display_device::EnumeratedDeviceList()> &enumerate,
    const std::function<void(const std::string &id, bool center_cursor)> &do_switch
  ) {
    using enum SimpleWeb::StatusCode;

    if (!allowed(request.perm, request.keyboard_enabled)) {
      return make_error(client_error_unauthorized, "permission_denied", "Keyboard input is not allowed for this client");
    }
    if (!request.streaming) {
      return make_error(client_error_forbidden, "not_streaming", "This client is not streaming");
    }
    if (!request.is_switch) {
      return {success_ok, list_json(enumerate(), capturing)};
    }
    if (request.id.empty()) {
      return make_error(client_error_bad_request, "missing_id", "Missing id parameter");
    }
    if (capturing.empty()) {
      return make_error(client_error_conflict, "not_capturing", "No display is being captured right now");
    }

    const auto devices = enumerate();
    if (std::none_of(devices.begin(), devices.end(), [&request](const auto &device) {
          return is_active(device) && device.m_device_id == request.id;
        })) {
      return make_error(client_error_not_found, "unknown_display", "No active display has this id");
    }

    do_switch(request.id, request.center_cursor && request.mouse_enabled && !!(request.perm & crypto::PERM::input_mouse));
    return {success_accepted, dump({{"id", request.id}})};
  }

  int pick_index(int event, const std::vector<std::string> &names, int current, const std::function<std::string()> &requested_name) {
    if (event != BY_ID) {
      return std::clamp(event, 0, (int) names.size() - 1);
    }

    const auto name = requested_name();
    const auto it = std::find(names.begin(), names.end(), name);
    if (name.empty() || it == names.end()) {
      BOOST_LOG(warning) << "Display switch: the requested display can't be captured or is gone, keeping the current one"sv;
      return current;
    }

    BOOST_LOG(info) << "Display switch: switching to "sv << name;
    return (int) (it - names.begin());
  }

  int resolve(int event, const std::vector<std::string> &names, int current, const std::function<std::string(const std::string &)> &display_name_of) {
    std::string name;
    bool center_cursor = false;
    const auto index = pick_index(event, names, current, [&]() {
      std::string id;
      {
        std::lock_guard lock {state_mutex};
        id = requested_id;
        center_cursor = requested_cursor;
      }
      return name = display_name_of(id);
    });

    // The shortcut and failed lookups never move the cursor.
    std::lock_guard lock {state_mutex};
    cursor_display = center_cursor && names[index] == name ? name : std::string {};
    return index;
  }

  void request_switch(const std::string &id, bool center_cursor) {
    {
      std::lock_guard lock {state_mutex};
      requested_id = id;
      requested_cursor = center_cursor;
    }
    mail::man->event<int>(mail::switch_display)->raise(BY_ID);
  }

  bool set_capturing(const std::string &display_name) {
    std::lock_guard lock {state_mutex};
    capturing_name = display_name;
    // If the requested display couldn't be opened, the capture went back to another one.
    const bool center_cursor = !cursor_display.empty() && cursor_display == display_name;
    cursor_display.clear();
    return center_cursor;
  }

  std::string get_capturing() {
    std::lock_guard lock {state_mutex};
    return capturing_name;
  }

  std::optional<std::pair<float, float>> cursor_target(const input::touch_port_t &port, const std::optional<util::point_t> &cursor) {
    if (!port || !cursor) {
      return std::nullopt;
    }

    // The part of the client's surface without the black bars, scaled back, is the monitor in desktop pixels.
    const float width = (port.width - 2 * port.client_offsetX) * port.scalar_inv;
    const float height = (port.height - 2 * port.client_offsetY) * port.scalar_inv;

    const auto x = cursor->x - port.offset_x;
    const auto y = cursor->y - port.offset_y;
    if (x >= 0 && y >= 0 && x < std::round(width) && y < std::round(height)) {
      return std::nullopt;
    }
    return std::pair {width / 2, height / 2};
  }

  std::optional<util::point_t> cursor_position() {
#ifdef _WIN32
    POINT p;
    if (!GetCursorPos(&p)) {
      // This thread may still be on another desktop (lock screen, UAC prompt).
      platf::syncThreadDesktop();
      if (!GetCursorPos(&p)) {
        return std::nullopt;
      }
    }
    // Same origin as display_t::offset_x and offset_y
    return util::point_t {(double) p.x - GetSystemMetrics(SM_XVIRTUALSCREEN), (double) p.y - GetSystemMetrics(SM_YVIRTUALSCREEN)};
#else
    return std::nullopt;
#endif
  }
}  // namespace display_switch
