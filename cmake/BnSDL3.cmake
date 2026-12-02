# BnSDL3.cmake — подключение SDL3 (лицензия Zlib).
# 1) Если SDL3 установлен в системе (find_package), берётся он.
# 2) Иначе исходники SDL3 скачиваются через FetchContent (git) по зафиксированному тегу
#    и собираются статически. Так же собирается и для web (emcmake): SDL3
#    официально поддерживает Emscripten.
#
# Офлайн-сборка: -DFETCHCONTENT_SOURCE_DIR_SDL3=/путь/к/SDL

set(BN_SDL3_TAG "release-3.4.20" CACHE STRING "SDL3 git tag used by FetchContent")

if(NOT EMSCRIPTEN)
  find_package(SDL3 CONFIG QUIET)
endif()

if(SDL3_FOUND)
  message(STATUS "SDL3: system package ${SDL3_VERSION}")
else()
  include(FetchContent)
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
  set(SDL_TESTS OFF CACHE BOOL "" FORCE)
  set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
  set(SDL_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
  if(EMSCRIPTEN)
    # M11.5 (размер загрузки): в браузере игре нужны окно, WebGL, события и звук. 2D-рендер SDL,
    # камера, джойстики и геймпады, датчики, диалоги, трей, GPU API не используются: без них
    # wasm меньше на 84 КБ (33 КБ в gzip). Для поддержки геймпада вернуть SDL_JOYSTICK (и HIDAPI).
    foreach(sub RENDER CAMERA DIALOG GPU HAPTIC HIDAPI JOYSTICK VIRTUAL_JOYSTICK POWER SENSOR TRAY OFFSCREEN DISKAUDIO)
      set(SDL_${sub} OFF CACHE BOOL "" FORCE)
    endforeach()
  endif()
  FetchContent_Declare(SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG        ${BN_SDL3_TAG}
    GIT_SHALLOW    TRUE
    GIT_PROGRESS   FALSE)
  FetchContent_MakeAvailable(SDL3)
  message(STATUS "SDL3: built from source (${BN_SDL3_TAG})")
endif()

if(TARGET SDL3::SDL3)
  set(BN_SDL3_TARGET SDL3::SDL3)
elseif(TARGET SDL3::SDL3-static)
  set(BN_SDL3_TARGET SDL3::SDL3-static)
else()
  message(FATAL_ERROR "SDL3 target not found")
endif()
