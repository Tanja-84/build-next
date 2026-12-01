#!/usr/bin/env bash
# package.sh BUILD_DIR OUT_DIR — папка для Windows: build_next.exe, мод «Шагоход», .bat-ярлыки,
# README.txt (UTF-8 с BOM и CRLF — Блокнот Windows 7 читает его правильно).
set -euo pipefail
build="$1"; out="$2/build-next-win7-x64"
here="$(cd "$(dirname "$0")" && pwd)"
rm -rf "$out"; mkdir -p "$out/mods"
cp "$build/build_next.exe" "$out/"
cp -r "$build/mods/strider" "$out/mods/"
crlf() { sed 's/$/\r/' "$1" > "$2"; }
for b in "$here"/bat/*.bat; do crlf "$b" "$out/$(basename "$b")"; done
{ printf '\xef\xbb\xbf'; sed 's/$/\r/' "$here/README.txt"; } > "$out/README.txt"
sha="${GITHUB_SHA:-$(git -C "$here" rev-parse HEAD 2>/dev/null || echo unknown)}"
printf 'Build-Next %s (commit %s), built %s\r\n' "${GITHUB_REF_NAME:-local}" "${sha:0:7}" "$(date -u +%Y-%m-%d)" > "$out/VERSION.txt"
( cd "$out" && sha256sum build_next.exe > build_next.exe.sha256 )
ls -la "$out"
