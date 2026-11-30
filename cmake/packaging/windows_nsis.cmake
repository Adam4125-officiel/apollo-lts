# NSIS Packaging
# see options at: https://cmake.org/cmake/help/latest/cpack_gen/nsis.html

set(CPACK_NSIS_INSTALLED_ICON_NAME "${PROJECT__DIR}\\\\${PROJECT_EXE}")

# apollo-lts: back up config and run the old uninstaller silently, before anything is changed.
# Replaces CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL (which runs the old uninstaller in .onInit, where no
# hook exists to back up first). CPACK_NSIS_EXTRA_PREINSTALL_COMMANDS is too late: with components, the
# component sections (file copy) come before "-Core installation". CPACK_NSIS_INSTALLATION_TYPES is
# inserted at top level right before the component sections, and CPack only fills it when install types are
# defined (this project defines none), so this hidden section runs first. If install types are ever added,
# put the generated InstType lines here too. CI checks the section order. See docs/lts/DECISIONS.md.
set(CPACK_NSIS_INSTALLATION_TYPES
        "
        ; apollo-lts: upgrade in place. Without this, an install in a custom folder is \\\"upgraded\\\" into the default
        ; folder, leaving its config behind. Every version (upstream too) writes this value, NSIS strips the quotes and
        ; the file name, and /D= still wins. It is here only because this string is emitted at the script's top level.
        InstallDirRegKey HKLM \\\"Software\\\\Microsoft\\\\Windows\\\\CurrentVersion\\\\Uninstall\\\\${CPACK_PACKAGE_INSTALL_DIRECTORY}\\\" \\\"UninstallString\\\"

        Section '-apollo-lts upgrade safety'
        ; apollo-lts: upgrade safety (docs/lts/DECISIONS.md). Runs before any file is installed or uninstalled.
        ; 1. Back up the existing config folder to config-backup-<timestamp> (Administrators/SYSTEM only).
        ;    apollo-lts: after a successful backup, only the newest 5 timestamped backups are kept
        ;    (config-backup-YYYYMMDD-HHMMSS, never the one just created); failures there are ignored.
        IfFileExists \\\"$INSTDIR\\\\config\\\\*.*\\\" 0 apollo_lts_no_backup
          nsExec::ExecToLog 'net stop ApolloService'
          Pop $0
          nsExec::ExecToStack 'powershell.exe -NoProfile -NonInteractive -Command \\\"Get-Date -Format yyyyMMdd-HHmmss\\\"'
          Pop $0
          Pop $1
          StrCpy $1 $1 15
          StrCmp $0 \\\"0\\\" apollo_lts_have_time 0
            StrCpy $1 \\\"upgrade\\\"
          apollo_lts_have_time:
          StrCpy $2 \\\"$INSTDIR\\\\config-backup-$1\\\"
          CreateDirectory \\\"$2\\\"
          nsExec::ExecToLog 'icacls \\\"$2\\\" /inheritance:r /grant:r *S-1-5-32-544:(OI)(CI)(F) *S-1-5-18:(OI)(CI)(F)'
          Pop $0
          nsExec::ExecToLog 'robocopy \\\"$INSTDIR\\\\config\\\" \\\"$2\\\" /E /COPY:DAT /R:1 /W:1 /NP'
          Pop $0
          StrCmp $0 \\\"error\\\" apollo_lts_backup_failed 0
          IntCmp $0 8 apollo_lts_backup_failed apollo_lts_backup_ok apollo_lts_backup_failed
          apollo_lts_backup_failed:
            nsExec::ExecToLog 'net start ApolloService'
            Pop $0
            MessageBox MB_OK|MB_ICONSTOP 'Could not back up $INSTDIR\\\\config to $2. Installation aborted; nothing was changed.' /SD IDOK
            Abort
          apollo_lts_backup_ok:
          DetailPrint 'Config backed up to $2'
          nsExec::ExecToLog `powershell.exe -NoProfile -NonInteractive -Command \\\"$$k = Split-Path -Leaf '$2'; Get-ChildItem -LiteralPath '$INSTDIR' -Directory -Filter 'config-backup-*' | Where-Object { $$_.Name -match '^config-backup-[0-9]{8}-[0-9]{6}$$' -and $$_.Name -ne $$k } | Sort-Object Name -Descending | Select-Object -Skip 4 | ForEach-Object { Remove-Item -LiteralPath $$_.FullName -Recurse -Force -ErrorAction SilentlyContinue }\\\"`
          Pop $0
        apollo_lts_no_backup:
        ; 2. Run the previous version's uninstaller silently (/S), like CMake's template does with
        ;    CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL. Its prompts default to No in silent mode, so config,
        ;    SudoVDA and Virtual Gamepad are kept. If it is missing or fails, install over the existing files.
        ReadRegStr $0 HKLM \\\"Software\\\\Microsoft\\\\Windows\\\\CurrentVersion\\\\Uninstall\\\\${CPACK_PACKAGE_INSTALL_DIRECTORY}\\\" \\\"UninstallString\\\"
        StrCmp $0 \\\"\\\" apollo_lts_no_uninstall 0
          StrCpy $2 $0 1 0
          StrCmp $2 '\\\"' 0 apollo_lts_q1
            StrCpy $0 $0 \\\"\\\" 1
          apollo_lts_q1:
          StrCpy $2 $0 1 -1
          StrCmp $2 '\\\"' 0 apollo_lts_q2
            StrCpy $0 $0 -1
          apollo_lts_q2:
          IfFileExists \\\"$0\\\" 0 apollo_lts_no_uninstall
          StrLen $2 \\\"\\\\Uninstall.exe\\\"
          StrCpy $3 $0 -$2
          DetailPrint 'Removing the previous version silently: $0'
          ClearErrors
          ExecWait '\\\"$0\\\" /S _?=$3'
          IfErrors 0 apollo_lts_no_uninstall
            DetailPrint 'Previous uninstaller failed; installing over the existing files'
        apollo_lts_no_uninstall:
        SectionEnd
        ")

# Extra install commands
# Restores permissions on the install directory
# Migrates config files from the root into the new config folder
# Install service
SET(CPACK_NSIS_EXTRA_INSTALL_COMMANDS
        "${CPACK_NSIS_EXTRA_INSTALL_COMMANDS}
        IfSilent +2 0
        # ExecShell 'open' 'https://docs.lizardbyte.dev/projects/sunshine'
        nsExec::ExecToLog 'icacls \\\"$INSTDIR\\\" /reset'
        nsExec::ExecToLog '\\\"$INSTDIR\\\\scripts\\\\update-path.bat\\\" add'
        nsExec::ExecToLog '\\\"$INSTDIR\\\\drivers\\\\sudovda\\\\install.bat\\\"'
        nsExec::ExecToLog '\\\"$INSTDIR\\\\scripts\\\\migrate-config.bat\\\"'
        nsExec::ExecToLog '\\\"$INSTDIR\\\\scripts\\\\add-firewall-rule.bat\\\"'
        nsExec::ExecToLog \
          'powershell.exe -NoProfile -ExecutionPolicy Bypass -File \\\"$INSTDIR\\\\scripts\\\\install-gamepad.ps1\\\"'
        nsExec::ExecToLog '\\\"$INSTDIR\\\\scripts\\\\install-service.bat\\\"'
        nsExec::ExecToLog '\\\"$INSTDIR\\\\scripts\\\\autostart-service.bat\\\"'
        NoController:
        ")

# Extra uninstall commands
# Uninstall service
set(CPACK_NSIS_EXTRA_UNINSTALL_COMMANDS
        "${CPACK_NSIS_EXTRA_UNINSTALL_COMMANDS}
        nsExec::ExecToLog '\\\"$INSTDIR\\\\scripts\\\\delete-firewall-rule.bat\\\"'
        nsExec::ExecToLog '\\\"$INSTDIR\\\\scripts\\\\uninstall-service.bat\\\"'
        nsExec::ExecToLog '\\\"$INSTDIR\\\\sunshine.exe\\\" --restore-nvprefs-undo'
        MessageBox MB_YESNO|MB_ICONQUESTION \
            'Do you want to remove Virtual Gamepad?' \
            /SD IDNO IDNO NoGamepad
            nsExec::ExecToLog \
              'powershell.exe -NoProfile -ExecutionPolicy Bypass -File \
                \\\"$INSTDIR\\\\scripts\\\\uninstall-gamepad.ps1\\\"'; \
              skipped if no
        NoGamepad:
        MessageBox MB_YESNO|MB_ICONQUESTION \
            'Do you want to remove SudoVDA Virtual Display Driver?' \
            /SD IDNO IDNO NoSudoVDA
            nsExec::ExecToLog '\\\"$INSTDIR\\\\drivers\\\\sudovda\\\\uninstall.bat\\\"'; skipped if no
        NoSudoVDA:
        ; apollo-lts: never delete the install dir (config, credentials, backups) when run silently
        IfSilent NoDelete
        MessageBox MB_YESNO|MB_ICONQUESTION \
            'Do you want to remove $INSTDIR (this includes the configuration, credentials, config backups, cover images, and settings)?' \
            /SD IDNO IDNO NoDelete
            RMDir /r \\\"$INSTDIR\\\"; skipped if no
        nsExec::ExecToLog '\\\"$INSTDIR\\\\scripts\\\\update-path.bat\\\" remove'
        NoDelete:
        ")

# Adding an option for the start menu
set(CPACK_NSIS_MODIFY_PATH OFF)
set(CPACK_NSIS_EXECUTABLES_DIRECTORY ".")
# This will be shown on the installed apps Windows settings
set(CPACK_NSIS_INSTALLED_ICON_NAME "sunshine.exe")
set(CPACK_NSIS_CREATE_ICONS_EXTRA
        "${CPACK_NSIS_CREATE_ICONS_EXTRA}
        SetOutPath '\$INSTDIR'
        CreateShortCut '\$SMPROGRAMS\\\\$STARTMENU_FOLDER\\\\${CMAKE_PROJECT_NAME}.lnk' \
            '\$INSTDIR\\\\sunshine.exe' '--shortcut'
        ")
set(CPACK_NSIS_DELETE_ICONS_EXTRA
        "${CPACK_NSIS_DELETE_ICONS_EXTRA}
        Delete '\$SMPROGRAMS\\\\$MUI_TEMP\\\\${CMAKE_PROJECT_NAME}.lnk'
        ")

# Checking for previous installed versions
# apollo-lts: OFF; the old uninstaller is run silently from the "-apollo-lts upgrade safety" section after
# the config backup (see CPACK_NSIS_INSTALLATION_TYPES above).
set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL "OFF")

# apollo-lts: links shown for the installed app in Windows settings
set(CPACK_NSIS_HELP_LINK "${SUNSHINE_PUBLISHER_ISSUE_URL}")
set(CPACK_NSIS_URL_INFO_ABOUT "${SUNSHINE_PUBLISHER_WEBSITE}")
set(CPACK_NSIS_CONTACT "${SUNSHINE_PUBLISHER_ISSUE_URL}")

# set(CPACK_NSIS_MENU_LINKS
#         "https://docs.lizardbyte.dev/projects/sunshine" "Sunshine documentation"
#         "https://app.lizardbyte.dev" "LizardByte Web Site"
#         "https://app.lizardbyte.dev/support" "LizardByte Support")
set(CPACK_NSIS_MANIFEST_DPI_AWARE true)
