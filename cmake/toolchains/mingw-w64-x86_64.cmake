# Кросс-сборка для Windows x64 компилятором MinGW-w64 (Linux → .exe). Workflow windows7.yml.
#
# Среда выполнения — msvcrt.dll: она есть в любой Windows начиная с XP, поэтому .exe запускается и
# на Windows 7 (UCRT из новых MSVC на Windows 7 без обновления KB2999226 нет). libgcc и winpthreads
# линкуются статически: рядом с .exe не нужно ни одной DLL MinGW. SDL3 собирается статически
# (BnSDL3.cmake) и функции новее Windows 7 ищет сам во время работы.
#
# Генераторы сборки (bn_sintab_gen, edmacro, spritebake, bnmaptool) — тоже .exe: их запускает Wine
# (CMAKE_CROSSCOMPILING_EMULATOR).
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR x86_64)
set(BN_MINGW_PREFIX x86_64-w64-mingw32)
set(CMAKE_C_COMPILER   ${BN_MINGW_PREFIX}-gcc)
set(CMAKE_CXX_COMPILER ${BN_MINGW_PREFIX}-g++)
set(CMAKE_RC_COMPILER  ${BN_MINGW_PREFIX}-windres)
set(CMAKE_FIND_ROOT_PATH /usr/${BN_MINGW_PREFIX})
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
# printf с %zu и %llu — реализация MinGW (C99), а не старая из msvcrt.dll
set(CMAKE_C_FLAGS_INIT "-D__USE_MINGW_ANSI_STDIO=1")
set(CMAKE_EXE_LINKER_FLAGS_INIT "-static -static-libgcc")
find_program(BN_WINE NAMES wine wine64)
if(BN_WINE)
  set(CMAKE_CROSSCOMPILING_EMULATOR ${BN_WINE})
endif()
