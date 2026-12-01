#!/usr/bin/env bash
# check_imports.sh EXE — проверка, что .exe запустится на Windows 7 (workflow windows7.yml).
#   - среда выполнения — msvcrt.dll, а не UCRT (ucrtbase.dll, api-ms-win-crt-*: на Windows 7 их нет
#     без обновления KB2999226) и не vcruntime*.dll;
#   - нет DLL, которых нет в Windows 7 (shcore.dll — 8.1, api-ms-win-* — наборы API Windows 8+);
#   - в импорте нет функций, появившихся после Windows 7 (новые функции SDL3 ищет сам во время работы);
#   - версия подсистемы PE — не выше 6.1 (Windows 7).
set -euo pipefail
exe="$1"
OBJDUMP="${OBJDUMP:-x86_64-w64-mingw32-objdump}"
dump="$("$OBJDUMP" -p "$exe")"
fail=0
dlls="$(printf '%s\n' "$dump" | sed -n 's/^\s*DLL Name: //p' | sort -fu)"
echo "DLL: $(echo $dlls)"
for d in $dlls; do
  case "$(echo "$d" | tr 'A-Z' 'a-z')" in
    api-ms-win-*|ext-ms-*|ucrtbase*.dll|vcruntime*.dll|msvcp*.dll|shcore.dll|libgcc*|libwinpthread*|libstdc++*|sdl3.dll)
      echo "FAIL: imports $d (not on a clean Windows 7 or not shipped)"; fail=1 ;;
  esac
done
# функции Windows 8 и новее (неполный, но заметный список)
newer='GetSystemTimePreciseAsFileTime SetThreadDescription GetThreadDescription CreateFile2 CopyFile2
WaitOnAddress WakeByAddressSingle WakeByAddressAll GetDpiForWindow GetDpiForSystem GetDpiForMonitor
SetProcessDpiAwareness SetProcessDpiAwarenessContext AdjustWindowRectExForDpi GetSystemMetricsForDpi
EnableNonClientDpiScaling GetPointerInfo GetPointerType GetPointerFrameInfo RegisterPointerInputTarget
PrefetchVirtualMemory GetCurrentThreadStackLimits InitializeSynchronizationBarrier EnterSynchronizationBarrier
VirtualAlloc2 MapViewOfFile3 GetOverlappedResultEx QueryUnbiasedInterruptTimePrecise DiscardVirtualMemory
OfferVirtualMemory ReclaimVirtualMemory CreateFileMappingFromApp IsImmersiveProcess GetPackageFamilyName
GetCurrentPackageFullName RoInitialize WindowsCreateString SetDefaultDllDirectories AddDllDirectory
RemoveDllDirectory GetDisplayAutoRotationPreferences SetDisplayAutoRotationPreferences CompareObjectHandles'
imports="$(printf '%s\n' "$dump" | awk '/Hint\/Ord|^\s+[0-9a-f]+\s+[0-9]+\s+[A-Za-z_]/{print $NF}' | sort -u)"
echo "imported functions: $(printf '%s\n' "$imports" | wc -l)"
for f in $newer; do
  if printf '%s\n' "$imports" | grep -qx "$f"; then echo "FAIL: imports $f (newer than Windows 7)"; fail=1; fi
done
maj="$(printf '%s\n' "$dump" | awk '/MajorSubsystemVersion/{print $2}')"
min="$(printf '%s\n' "$dump" | awk '/MinorSubsystemVersion/{print $2}')"
echo "subsystem version: $maj.$min"
if [ "$maj" -gt 6 ] || { [ "$maj" -eq 6 ] && [ "$min" -gt 1 ]; }; then echo "FAIL: subsystem version above 6.1"; fail=1; fi
[ "$fail" -eq 0 ] && echo "OK: $exe — Windows 7 imports" || exit 1
