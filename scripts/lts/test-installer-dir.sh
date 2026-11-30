#!/usr/bin/env bash
# apollo-lts: check that the installer upgrades in place (CI only, MSYS2).
#
# Builds tiny installers from the InstallDir and InstallDirRegKey lines of the generated project.nsi, then runs
# them against a registry value written the way CPack's template writes it. Nothing else of Apollo is installed.
#
# Usage: test-installer-dir.sh <path to the generated project.nsi>
set -euo pipefail

# It overwrites Apollo's uninstall registry key: never run it on a real machine.
[[ "${GITHUB_ACTIONS:-}" == "true" ]] || { echo "only runs in GitHub Actions" >&2; exit 1; }

nsi=$1
install_dir=$(grep -E '^[[:space:]]*InstallDir "' "$nsi" | tr -d '\r')
reg_key=$(grep -E '^[[:space:]]*InstallDirRegKey ' "$nsi" | tr -d '\r')
echo "$install_dir"
echo "$reg_key"
[[ $(grep -c . <<<"$install_dir") == 1 && $(grep -c . <<<"$reg_key") == 1 ]]
grep -qF 'InstallDirRegKey HKLM "Software\Microsoft\Windows\CurrentVersion\Uninstall\Apollo" "UninstallString"' <<<"$reg_key"

work=$(mktemp -d)
cd "$work"
result_win=$(cygpath -w "$work/result.txt")
uninstall_key='Software\Microsoft\Windows\CurrentVersion\Uninstall\Apollo'

# build <name> <script lines run by the installer> [top-level lines]
build() {
  {
    echo 'RequestExecutionLevel admin'
    echo 'SilentInstall silent'
    echo "OutFile \"$1.exe\""
    printf '%s\n' "${3:-}"
    echo 'Section'
    printf '%s\n' "$2"
    echo 'SectionEnd'
  } >"$1.nsi"
  MSYS2_ARG_CONV_EXCL='*' makensis -V2 "$1.nsi"
}

report='FileOpen $0 "'"$result_win"'" w
FileWrite $0 "$INSTDIR"
FileClose $0'
build probe "$report" "$install_dir
$reg_key"
# Refuse to touch an existing key, then write and remove it with the installer's own registry view.
build seed_check "ReadRegStr \$1 HKLM \"$uninstall_key\" \"UninstallString\"
StrCpy \$INSTDIR \$1
$report"
custom='C:\apollo lts test\My Apollo'
build seed_quoted "WriteRegStr HKLM \"$uninstall_key\" \"UninstallString\" '\"$custom\\Uninstall.exe\"'"
build unseed "DeleteRegKey HKLM \"$uninstall_key\""

run() {
  rm -f result.txt
  MSYS2_ARG_CONV_EXCL='*' "./$1.exe" "${@:2}"
}

expect() {
  local what=$1 want=$2
  shift 2
  run probe "$@"
  local got
  got=$(cat result.txt)
  echo "$what: $got"
  [[ "$got" == "$want" ]] || { echo "FAILED: expected $want" >&2; exit 1; }
}

run seed_check /S
[[ -z $(cat result.txt) ]] || { echo "an Apollo uninstall key already exists; not touching it" >&2; exit 1; }

default="$(cygpath -w -F 38)\\Apollo"  # CSIDL_PROGRAM_FILES: C:\Program Files for this 64-bit shell
expect "no previous install" "$default" /S

trap 'run unseed /S' EXIT
run seed_quoted /S
expect "previous install in a custom folder" "$custom" /S
expect "explicit /D= wins" 'C:\other-dir' /S '/D=C:\other-dir'
echo "installer directory test passed"
