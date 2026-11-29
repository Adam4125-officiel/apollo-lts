#!/usr/bin/env bash
# apollo-lts: sign / verify a release installer for the auto-updater (docs/lts/FEATURE-auto-update.md).
#
# Signed message (exact bytes, each line ends with \n):
#   apollo-lts-update-sig-v1
#   sha256=<64 lowercase hex of SHA-256(installer)>
#   version=<X.Y.Z or X.Y.Z-rc.N>
#   channel=<stable|rc>        (rc if and only if the version has -rc.N)
# Signature file: 128 lowercase hex chars (64-byte Ed25519 signature) + "\n".
#
# Usage:
#   sign-release.sh sign   --key <private.pem|-> --installer Apollo.exe --version 1.0.1 \
#                          [--channel stable|rc] [--expect-pubkey <hex>]... [--out Apollo.exe.sig]
#   sign-release.sh verify --pubkey <hex> [--pubkey <hex>]... --installer Apollo.exe --version 1.0.1 \
#                          [--channel stable|rc] --sig Apollo.exe.sig
#   sign-release.sh pubkey --key <private.pem|->        # prints the raw public key (hex)
#   sign-release.sh message --installer Apollo.exe --version 1.0.1   # prints the message that gets signed
#
# --key - reads the PEM private key from stdin (nothing is written outside a private temp dir, which is removed).
# --expect-pubkey: refuse to sign unless the key's public half is one of these (e.g. the keys in
# src/update_pubkeys.h). Requires OpenSSL >= 3.0 (Ed25519 with -rawin); LibreSSL is not supported.
set -euo pipefail

die() { echo "sign-release: $*" >&2; exit 1; }

cmd="${1:-}"; shift || true
key="" installer="" version="" channel="" out="" sig=""
pubkeys=() expect=()
while [[ $# -gt 0 ]]; do
  case "$1" in
    --key) key="$2"; shift 2 ;;
    --installer) installer="$2"; shift 2 ;;
    --version) version="$2"; shift 2 ;;
    --channel) channel="$2"; shift 2 ;;
    --out) out="$2"; shift 2 ;;
    --sig) sig="$2"; shift 2 ;;
    --pubkey) pubkeys+=("$2"); shift 2 ;;
    --expect-pubkey) expect+=("$2"); shift 2 ;;
    *) die "unknown argument: $1" ;;
  esac
done

command -v openssl >/dev/null || die "openssl not found"
ossl_ver=$(openssl version)
[[ "$ossl_ver" =~ ^OpenSSL\ ([3-9]|[1-9][0-9])\. ]] || die "need OpenSSL >= 3.0, found: $ossl_ver"

umask 077
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

hex_to_bin() {  # hex string -> binary file
  local hex="$1" outfile="$2"
  [[ "$hex" =~ ^([0-9a-fA-F]{2})+$ ]] || die "invalid hex"
  printf '%b' "$(printf '%s' "$hex" | sed 's/../\\x&/g')" > "$outfile"
}

bin_to_hex() {
  od -An -v -tx1 "$1" | tr -d ' \n'
}

check_version() {
  [[ "$version" =~ ^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)(-rc\.(0|[1-9][0-9]*))?$ ]] \
    || die "version must be X.Y.Z or X.Y.Z-rc.N (no leading v): '$version'"
  local derived=stable
  [[ "$version" == *-rc.* ]] && derived=rc
  if [[ -n "$channel" && "$channel" != "$derived" ]]; then
    die "channel '$channel' does not match version '$version' (expected '$derived')"
  fi
  channel="$derived"
}

load_key() {
  [[ -n "$key" ]] || die "--key is required"
  if [[ "$key" == "-" ]]; then
    cat > "$tmp/key.pem"
  else
    [[ -f "$key" ]] || die "key file not found: $key"
    cp "$key" "$tmp/key.pem"
  fi
  openssl pkey -in "$tmp/key.pem" -noout 2>/dev/null || die "cannot read the private key"
  openssl pkey -in "$tmp/key.pem" -text_pub -noout 2>/dev/null | grep -q "ED25519" || die "key is not Ed25519"
}

key_pubhex() {
  openssl pkey -in "$tmp/key.pem" -pubout -outform DER 2>/dev/null > "$tmp/pub.der"
  # SPKI DER for Ed25519 is a fixed 12-byte prefix + the raw 32-byte key.
  tail -c 32 "$tmp/pub.der" > "$tmp/pub.raw"
  bin_to_hex "$tmp/pub.raw"
}

write_message() {
  [[ -n "$installer" && -f "$installer" ]] || die "--installer file is required"
  check_version
  local sha
  sha=$(openssl dgst -sha256 -r "$installer" | cut -c1-64)
  [[ "$sha" =~ ^[0-9a-f]{64}$ ]] || die "could not hash the installer"
  printf 'apollo-lts-update-sig-v1\nsha256=%s\nversion=%s\nchannel=%s\n' "$sha" "$version" "$channel" > "$tmp/msg"
}

verify_with() {  # verify_with <pubkey hex> <sig bin> -> exit status
  local pk="${1,,}"
  [[ "$pk" =~ ^[0-9a-f]{64}$ ]] || die "public key must be 64 hex chars"
  hex_to_bin "302a300506032b6570032100$pk" "$tmp/vpub.der"
  openssl pkeyutl -verify -pubin -keyform DER -inkey "$tmp/vpub.der" -rawin -in "$tmp/msg" -sigfile "$2" >/dev/null 2>&1
}

case "$cmd" in
  pubkey)
    load_key
    key_pubhex; echo
    ;;
  message)
    write_message
    cat "$tmp/msg"
    ;;
  sign)
    load_key
    write_message
    pub=$(key_pubhex)
    if [[ ${#expect[@]} -gt 0 ]]; then
      ok=0
      for e in "${expect[@]}"; do [[ "${e,,}" == "$pub" ]] && ok=1; done
      [[ $ok -eq 1 ]] || die "the signing key ($pub) is not one of the expected public keys"
    fi
    openssl pkeyutl -sign -inkey "$tmp/key.pem" -rawin -in "$tmp/msg" -out "$tmp/sig.bin" || die "signing failed"
    [[ $(wc -c < "$tmp/sig.bin") -eq 64 ]] || die "unexpected signature length"
    verify_with "$pub" "$tmp/sig.bin" || die "self-check of the new signature failed"
    sighex=$(bin_to_hex "$tmp/sig.bin")
    if [[ -n "$out" ]]; then
      printf '%s\n' "$sighex" > "$out"
      echo "sign-release: signed version=$version channel=$channel with key $pub -> $out" >&2
    else
      printf '%s\n' "$sighex"
    fi
    ;;
  verify)
    [[ ${#pubkeys[@]} -gt 0 ]] || die "--pubkey is required"
    [[ -n "$sig" && -f "$sig" ]] || die "--sig file is required"
    write_message
    sighex=$(tr -d '\r\n' < "$sig")
    [[ "$sighex" =~ ^[0-9a-f]{128}$ ]] || die "malformed signature file"
    hex_to_bin "$sighex" "$tmp/sig.bin"
    for pk in "${pubkeys[@]}"; do
      if verify_with "$pk" "$tmp/sig.bin"; then
        echo "sign-release: OK version=$version channel=$channel key=${pk,,}" >&2
        exit 0
      fi
    done
    die "signature INVALID for version=$version channel=$channel"
    ;;
  *)
    sed -n '2,24p' "$0" >&2
    exit 2
    ;;
esac
