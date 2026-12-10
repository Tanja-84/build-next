# BnCleanRoom.cmake — CTest clean_room (M11.6, ADR-0001): «чистая комната» и лицензионная гигиена.
#
#   cmake -DSRC=<корень репозитория> -P cmake/BnCleanRoom.cmake
#
# Проверяет файлы проекта (кроме third_party/, build*/, .git/, node_modules/):
#  1. В своём коде нет чужих уведомлений об авторском праве и текстов лицензий: строк «Copyright (C)»,
#     «Copyright ©», «Copyright 2009»,
#     «GNU General Public License», «Permission is hereby granted», «BUILDLIC», «All rights reserved».
#     Такие строки значат, что в код попал чужой фрагмент. Ссылки на имена функций Build и Duke3D
#     в комментариях ADR-0001 разрешает — их проверка не трогает.
#  2. В репозитории нет игровых данных Build/Duke3D: расширений .grp .art .con .voc .rts .dmo .map
#     (BNMAP — свой формат) и файлов с сигнатурой архива GRP («KenSilverman» в начале).
#  3. У каждого каталога third_party/* есть файл LICENSE, и он упомянут в THIRD-PARTY.md.
# Документы (*.md, docs/) не проверяются по п. 1: они цитируют лицензии и источники намеренно.
# Картинки, звуки и пакеты музыки базового контента (game/content: *.tga, *.wav, *.bnsounds) и списки
# источников (*.tsv) — тоже: это
# данные, а не код; их происхождение — THIRD-PARTY.md, раздел «Ассеты» (ADR-0018).
cmake_minimum_required(VERSION 3.25)
if(NOT SRC)
  message(FATAL_ERROR "clean_room: SRC is required")
endif()

set(code_dirs src game web mods tools tests scripts cmake shaders packaging .github)
set(bad 0)
set(checked 0)
foreach(d IN LISTS code_dirs)
  if(NOT IS_DIRECTORY "${SRC}/${d}")
    continue()
  endif()
  file(GLOB_RECURSE files LIST_DIRECTORIES false "${SRC}/${d}/*")
  foreach(f IN LISTS files)
    file(RELATIVE_PATH rel "${SRC}" "${f}")
    if(rel MATCHES "(^|/)node_modules/|\\.(png|obj|mtl|md|tga|wav|tsv|bnsounds)$" OR rel STREQUAL "cmake/BnCleanRoom.cmake")
      continue()
    endif()
    math(EXPR checked "${checked} + 1")
    file(STRINGS "${f}" hits REGEX "([Cc]opyright|COPYRIGHT) *(\\(|©|[0-9])|GNU (Lesser )?General Public License|Permission is hereby granted|BUILDLIC|[Aa]ll [Rr]ights [Rr]eserved")
    if(hits)
      list(GET hits 0 first)
      message(SEND_ERROR "clean_room: ${rel}: a third-party notice in our code: ${first}")
      math(EXPR bad "${bad} + 1")
    endif()
  endforeach()
endforeach()

file(GLOB_RECURSE all LIST_DIRECTORIES false "${SRC}/*")
foreach(f IN LISTS all)
  file(RELATIVE_PATH rel "${SRC}" "${f}")
  if(rel MATCHES "^(\\.git|build[^/]*)/|(^|/)node_modules/")
    continue()
  endif()
  string(TOLOWER "${rel}" low)
  if(low MATCHES "\\.(grp|art|con|voc|rts|dmo|map)$")
    message(SEND_ERROR "clean_room: ${rel}: Build/Duke3D game data must not be in the repository (ADR-0001)")
    math(EXPR bad "${bad} + 1")
  endif()
  file(READ "${f}" head LIMIT 12)
  if(head STREQUAL "KenSilverman")
    message(SEND_ERROR "clean_room: ${rel}: a GRP archive must not be in the repository (ADR-0001)")
    math(EXPR bad "${bad} + 1")
  endif()
endforeach()

set(tp "")
if(EXISTS "${SRC}/THIRD-PARTY.md")
  file(READ "${SRC}/THIRD-PARTY.md" tp)
endif()
file(GLOB libs LIST_DIRECTORIES true "${SRC}/third_party/*")
foreach(l IN LISTS libs)
  if(NOT IS_DIRECTORY "${l}")
    continue()
  endif()
  get_filename_component(name "${l}" NAME)
  if(NOT EXISTS "${l}/LICENSE" AND NOT EXISTS "${l}/LICENSE.txt" AND NOT EXISTS "${l}/COPYING")
    message(SEND_ERROR "clean_room: third_party/${name}: no LICENSE file")
    math(EXPR bad "${bad} + 1")
  endif()
  string(FIND "${tp}" "third_party/${name}" at)
  if(at EQUAL -1)
    message(SEND_ERROR "clean_room: third_party/${name} is not listed in THIRD-PARTY.md")
    math(EXPR bad "${bad} + 1")
  endif()
endforeach()

if(bad GREATER 0)
  message(FATAL_ERROR "clean_room: ${bad} problem(s)")
endif()
message(STATUS "clean_room: ${checked} code files without third-party notices, no Build/Duke3D game data, third_party/ listed")
