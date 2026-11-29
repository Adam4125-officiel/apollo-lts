/**
 * @file src/updater/platform.cpp
 * @brief apollo-lts: OS-specific parts of the auto-updater (Windows; stubs elsewhere).
 */
// local includes
#include "platform.h"

// standard includes
#include <memory>

#ifdef _WIN32
  // platform includes
  #include <windows.h>
  #include <aclapi.h>
  #include <sddl.h>
  #include <shlobj.h>
  #include <wtsapi32.h>

namespace updater::platform {
  namespace {
    std::wstring widen(const std::string &s) {
      if (s.empty()) {
        return {};
      }
      int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
      std::wstring w(static_cast<std::size_t>(n), L'\0');
      MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), n);
      return w;
    }

    // SYSTEM and Administrators: full control, inherited by children; inheritance from the parent removed.
    constexpr const wchar_t *PROTECTED_SDDL = L"O:SYG:SYD:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)";

    struct local_free_t {
      void operator()(void *p) const {
        LocalFree(p);
      }
    };

    bool secure_dir(const std::filesystem::path &dir, bool create, bool &missing, std::string &error) {
      missing = false;
      PSECURITY_DESCRIPTOR raw_sd = nullptr;
      if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(PROTECTED_SDDL, SDDL_REVISION_1, &raw_sd, nullptr)) {
        error = "cannot build security descriptor (" + std::to_string(GetLastError()) + ")";
        return false;
      }
      std::unique_ptr<void, local_free_t> sd {raw_sd};

      DWORD attrs = GetFileAttributesW(dir.c_str());
      if (attrs == INVALID_FILE_ATTRIBUTES) {
        if (!create) {
          missing = true;
          return false;
        }
        SECURITY_ATTRIBUTES sa {sizeof(sa), raw_sd, FALSE};
        if (!CreateDirectoryW(dir.c_str(), &sa)) {
          error = "cannot create " + dir.string() + " (" + std::to_string(GetLastError()) + ")";
          return false;
        }
        attrs = GetFileAttributesW(dir.c_str());
      }
      if (attrs == INVALID_FILE_ATTRIBUTES || !(attrs & FILE_ATTRIBUTE_DIRECTORY) || (attrs & FILE_ATTRIBUTE_REPARSE_POINT)) {
        error = dir.string() + " is not a plain directory";
        return false;
      }

      PSID owner = nullptr;
      PSECURITY_DESCRIPTOR raw_existing = nullptr;
      if (GetNamedSecurityInfoW(dir.c_str(), SE_FILE_OBJECT, OWNER_SECURITY_INFORMATION, &owner, nullptr, nullptr, nullptr, &raw_existing) != ERROR_SUCCESS) {
        error = "cannot read the owner of " + dir.string();
        return false;
      }
      std::unique_ptr<void, local_free_t> existing {raw_existing};
      if (!owner || !(IsWellKnownSid(owner, WinLocalSystemSid) || IsWellKnownSid(owner, WinBuiltinAdministratorsSid))) {
        error = dir.string() + " is owned by an account other than SYSTEM/Administrators; refusing to use it";
        return false;
      }

      // (Re-)apply the protected DACL so a directory created by an administrator with default ACLs is locked down too.
      BOOL present = FALSE, defaulted = FALSE;
      PACL dacl = nullptr;
      if (!GetSecurityDescriptorDacl(raw_sd, &present, &dacl, &defaulted) || !present || !dacl) {
        error = "cannot read the protected DACL";
        return false;
      }
      if (SetNamedSecurityInfoW(const_cast<LPWSTR>(dir.c_str()), SE_FILE_OBJECT, DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION, nullptr, nullptr, dacl, nullptr) != ERROR_SUCCESS) {
        error = "cannot set the DACL of " + dir.string();
        return false;
      }
      return true;
    }
  }  // namespace

  bool supported() {
    return true;
  }

  std::optional<std::filesystem::path> secure_updates_dir(bool create, std::string &error) {
    wchar_t buf[MAX_PATH] {};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_COMMON_APPDATA, nullptr, SHGFP_TYPE_CURRENT, buf))) {
      error = "cannot locate ProgramData";
      return std::nullopt;
    }
    const std::filesystem::path base = std::filesystem::path(buf) / L"apollo-lts";
    const std::filesystem::path dir = base / L"updates";
    bool missing = false;
    if (!secure_dir(base, create, missing, error) || !secure_dir(dir, create, missing, error)) {
      return std::nullopt;
    }
    return dir;
  }

  std::optional<std::chrono::seconds> input_idle() {
    LASTINPUTINFO lii {};
    lii.cbSize = sizeof(lii);
    if (!GetLastInputInfo(&lii)) {
      return std::nullopt;
    }
    const DWORD idle_ms = GetTickCount() - lii.dwTime;  // unsigned arithmetic handles the 49.7-day wrap
    return std::chrono::seconds(idle_ms / 1000);
  }

  bool user_busy() {
    QUERY_USER_NOTIFICATION_STATE state {};
    if (SHQueryUserNotificationState(&state) != S_OK) {
      return false;
    }
    return state == QUNS_BUSY || state == QUNS_RUNNING_D3D_FULL_SCREEN || state == QUNS_PRESENTATION_MODE;
  }

  bool launch_helper(const std::filesystem::path &script, const std::vector<std::wstring> &args, const std::filesystem::path &working_dir, std::string &error) {
    wchar_t sysdir[MAX_PATH] {};
    if (!GetSystemDirectoryW(sysdir, MAX_PATH)) {
      error = "cannot locate the system directory";
      return false;
    }
    const std::wstring ps = std::wstring(sysdir) + L"\\WindowsPowerShell\\v1.0\\powershell.exe";
    auto quote = [](const std::wstring &s) {
      return L"\"" + s + L"\"";  // callers only pass validated paths/values without quotes
    };
    std::wstring cmd = quote(ps) + L" -NoProfile -NonInteractive -ExecutionPolicy Bypass -WindowStyle Hidden -File " + quote(script.wstring());
    for (const auto &a : args) {
      if (a.find(L'"') != std::wstring::npos) {
        error = "invalid helper argument";
        return false;
      }
      cmd += L" " + quote(a);
    }

    STARTUPINFOW si {};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi {};
    // Break away from the service's job object (KILL_ON_JOB_CLOSE): the installer stops the service.
    const DWORD flags = CREATE_BREAKAWAY_FROM_JOB | CREATE_NO_WINDOW | CREATE_NEW_PROCESS_GROUP | CREATE_UNICODE_ENVIRONMENT;
    if (!CreateProcessW(ps.c_str(), cmd.data(), nullptr, nullptr, FALSE, flags, nullptr, working_dir.c_str(), &si, &pi)) {
      error = "cannot start the update helper (" + std::to_string(GetLastError()) + ")";
      return false;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
  }

  bool confirm_dialog(const std::string &title, const std::string &text) {
    auto wtitle = widen(title);
    auto wtext = widen(text);
    DWORD response = 0;
    const DWORD session = WTSGetActiveConsoleSessionId();
    if (session == 0xFFFFFFFF) {
      return false;
    }
    if (!WTSSendMessageW(WTS_CURRENT_SERVER_HANDLE, session, wtitle.data(), static_cast<DWORD>(wtitle.size() * sizeof(wchar_t)), wtext.data(), static_cast<DWORD>(wtext.size() * sizeof(wchar_t)), MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2 | MB_SETFOREGROUND | MB_TOPMOST, 120, &response, TRUE)) {
      return false;
    }
    return response == IDYES;
  }
}  // namespace updater::platform

#else

namespace updater::platform {
  bool supported() {
    return false;
  }

  std::optional<std::filesystem::path> secure_updates_dir(bool, std::string &error) {
    error = "auto-update is only supported on Windows";
    return std::nullopt;
  }

  std::optional<std::chrono::seconds> input_idle() {
    return std::nullopt;
  }

  bool user_busy() {
    return false;
  }

  bool launch_helper(const std::filesystem::path &, const std::vector<std::wstring> &, const std::filesystem::path &, std::string &error) {
    error = "auto-update is only supported on Windows";
    return false;
  }

  bool confirm_dialog(const std::string &, const std::string &) {
    return false;
  }
}  // namespace updater::platform

#endif
