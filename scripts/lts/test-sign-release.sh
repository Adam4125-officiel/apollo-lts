#!/usr/bin/env bash
# apollo-lts: self-test of sign-release.sh with throwaway keys (runs in CI on every build; never uses real keys).
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
sign="$here/sign-release.sh"
umask 077
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"

openssl genpkey -algorithm ed25519 -out primary.pem 2>/dev/null
openssl genpkey -algorithm ed25519 -out recovery.pem 2>/dev/null
openssl genpkey -algorithm ed25519 -out other.pem 2>/dev/null
head -c 300000 /dev/urandom > Apollo.exe
p=$("$sign" pubkey --key primary.pem)
r=$("$sign" pubkey --key - < recovery.pem)
o=$("$sign" pubkey --key other.pem)

fail=0
expect_ok() { if "$@" 2>/dev/null; then echo "ok:   ${*:2}" | cut -c1-110; else echo "FAIL (expected success): ${*:2}"; fail=1; fi; }
expect_fail() { if "$@" 2>/dev/null; then echo "FAIL (expected failure): ${*:2}"; fail=1; else echo "ok:   rejected: ${*:2}" | cut -c1-110; fi; }

expect_ok "$sign" sign --key primary.pem --installer Apollo.exe --version 1.2.3-rc.4 --expect-pubkey "$p" --out rc.sig
expect_ok "$sign" sign --key - --installer Apollo.exe --version 1.2.3 --expect-pubkey "$p" --out stable.sig < primary.pem
expect_ok "$sign" sign --key recovery.pem --installer Apollo.exe --version 1.3.0 --out recovery.sig
[[ $(tr -d '\n' < rc.sig | wc -c) -eq 128 ]] || { echo "FAIL: signature file is not 128 hex chars"; fail=1; }

expect_ok   "$sign" verify --pubkey "$p" --installer Apollo.exe --version 1.2.3-rc.4 --sig rc.sig
expect_ok   "$sign" verify --pubkey "$p" --installer Apollo.exe --version 1.2.3 --sig stable.sig
expect_ok   "$sign" verify --pubkey "$p" --pubkey "$r" --installer Apollo.exe --version 1.3.0 --sig recovery.sig
expect_fail "$sign" verify --pubkey "$p" --installer Apollo.exe --version 1.2.3-rc.5 --sig rc.sig        # wrong version
expect_fail "$sign" verify --pubkey "$p" --installer Apollo.exe --version 1.2.3 --sig rc.sig             # rc as stable
expect_fail "$sign" verify --pubkey "$o" --installer Apollo.exe --version 1.2.3 --sig stable.sig         # wrong key
printf 'x' >> Apollo.exe
expect_fail "$sign" verify --pubkey "$p" --installer Apollo.exe --version 1.2.3 --sig stable.sig         # tampered
expect_fail "$sign" sign --key primary.pem --installer Apollo.exe --version 1.2.3 --expect-pubkey "$o"   # key mismatch
expect_fail "$sign" sign --key primary.pem --installer Apollo.exe --version 1.2.3 --channel rc           # channel mismatch
expect_fail "$sign" sign --key primary.pem --installer Apollo.exe --version v1.2.3                       # bad version
expect_fail "$sign" sign --key primary.pem --installer Apollo.exe --version 1.2.3-beta.1                 # bad version

# The message format must match the C++ verifier (tests/unit/test_updater.cpp, ScriptCrossCheckVector).
printf 'apollo-lts cross-check installer\n' > vec.exe
want=$'apollo-lts-update-sig-v1\nsha256=4748101d6a70d4571e062e3d0636ac8894d3e56d1fc23e654b7812fcbeee5402\nversion=1.2.3-rc.4\nchannel=rc'
got=$("$sign" message --installer vec.exe --version 1.2.3-rc.4)
[[ "$got" == "$want" ]] && echo "ok:   message format" || { echo "FAIL: message format"; fail=1; }
printf '525b057634e2b85e8c901a1af503fa52a9cc686cce890a37e9b35ebf599df206136cc2633cdb3143144729ca6f022b629e8e06e65985d67421df1c632bbd0c08\n' > vec.sig
expect_ok "$sign" verify --pubkey f07eccfa37c1d2544539ef221c172b5eb69063e7a8012799c4a20c2c41e314a3 --installer vec.exe --version 1.2.3-rc.4 --sig vec.sig

[[ $fail -eq 0 ]] && echo "sign-release self-test passed" || { echo "sign-release self-test FAILED"; exit 1; }
