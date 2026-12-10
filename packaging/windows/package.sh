#!/usr/bin/env bash
# package.sh BUILD_DIR OUT_DIR NAME win7|win10 [WEB_DIR] — папка для Windows: build_next.exe, базовый контент
# (content/: тайлы, звуки, музыка — ADR-0018/0019), мод «Шагоход», журнал slice.journal (режим «уровень строится сам»),
# tools\ (замер и проверка сети на одном компьютере — для разработки; игра — из главного меню build_next.exe,
# DEVLOG #052), README.txt (UTF-8 с BOM и CRLF — Блокнот Windows 7 читает его правильно),
# LICENSE.txt и THIRD-PARTY.txt (M11.6),
# веб-сборка в web/ (M10.4: хост отдаёт её браузерам в локальной сети).
#   win7  — сборка MinGW-w64 (msvcrt.dll): Windows 7 SP1 и новее, в том числе слабые машины;
#   win10 — сборка Microsoft Visual C++ (UCRT, она встроена в Windows 10): Windows 10 и 11.
set -euo pipefail
build="$1"; out="$2/$3"; profile="$4"; webdir="${5:-}"
here="$(cd "$(dirname "$0")" && pwd)"
case "$profile" in
  win7)  os="Windows 7 SP1 и новее"; req="Windows 7 SP1 (64-битная) или новее (8, 10, 11)."
         cc="MinGW-w64 GCC, среда выполнения msvcrt.dll (есть в любой Windows)" ;;
  win10) os="Windows 10 и 11"; req="Windows 10 или 11 (64-битная). Для Windows 7 — пакет build-next-win7-x64."
         cc="Microsoft Visual C++ 2022, среда выполнения UCRT (встроена в Windows 10) статически" ;;
  *) echo "profile: win7 | win10" >&2; exit 2 ;;
esac
rm -rf "$out"; mkdir -p "$out/mods"
cp "$build/build_next.exe" "$out/"
cp -r "$build/mods/strider" "$out/mods/"
cp -r "$build/content" "$out/"                     # ADR-0018/0019: тайлы, звуки и музыка базового контента
cp "$build/slice.journal" "$out/"                  # DEVLOG #052: Games → «Level builds itself» (журнал редактора)
if [ -n "$webdir" ]; then mkdir -p "$out/web" && cp -r "$webdir"/. "$out/web/"; fi
# ADR-0016, шаг 1 (позже, решение автора 2026-12-02): сюда — cloudflared.exe (тоннель для игры через интернет
# со страницы HTTPS; для пакета win7 — сборка Go 1.20), его лицензия Apache 2.0 — в THIRD-PARTY, ярлык
# host-internet.bat (--host N --tunnel). Пока тоннеля нет: --tunnel отвечает «пока нет» (src/platform/net_tunnel.h).
crlf() { sed 's/$/\r/' "$1" > "$2"; }
mkdir -p "$out/tools"                              # DEVLOG #052: режимы — в меню программы, .bat — только для разработки
for b in "$here"/tools/*.bat; do crlf "$b" "$out/tools/$(basename "$b")"; done
# M11.6: лицензия (0BSD, ADR-0017) и уведомления сторонних компонентов (THIRD-PARTY.md) — UTF-8 с BOM
# и CRLF для Блокнота. Пакет win7: уведомления среды выполнения MinGW-w64 (она входит в .exe статически).
txt() { { printf '\xef\xbb\xbf'; sed 's/$/\r/' "$1"; } > "$2"; }
txt "$here/../../LICENSE" "$out/LICENSE.txt"
txt "$here/../../THIRD-PARTY.md" "$out/THIRD-PARTY.txt"
if [ "$profile" = win7 ]; then
  mw=/usr/share/doc/mingw-w64-common/copyright
  [ -f "$mw" ] || { echo "$mw not found (package mingw-w64-common)" >&2; exit 1; }
  mkdir -p "$out/licenses" && txt "$mw" "$out/licenses/mingw-w64-runtime.txt"
fi
{ printf '\xef\xbb\xbf'; sed -e "s|@OS@|$os|g" -e "s|@REQ@|$req|g" -e "s|@CC@|$cc|g" -e 's/$/\r/' "$here/README.txt"; } > "$out/README.txt"
sha="${GITHUB_SHA:-$(git -C "$here" rev-parse HEAD 2>/dev/null || echo unknown)}"
printf 'Build-Next %s, %s (commit %s), built %s\r\n' "${GITHUB_REF_NAME:-local}" "$profile" "${sha:0:7}" "$(date -u +%Y-%m-%d)" > "$out/VERSION.txt"
( cd "$out" && sha256sum build_next.exe > build_next.exe.sha256 )
ls -la "$out"
