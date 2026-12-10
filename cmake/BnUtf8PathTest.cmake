# BnUtf8PathTest.cmake — DEVLOG #054: режимы меню с файлами рядом с программой (мод «Шагоход», журнал «уровень
# строится сам») из папки с русскими буквами и пробелами. В Windows fopen понимает путь в ANSI, а путь к программе
# SDL отдаёт в UTF-8: такие режимы не начинались. Программа, мод и журнал копируются в такую папку; запуск —
# 1) из пустого постороннего каталога (сработает только путь от каталога программы, UTF-8 → _wfopen),
# 2) из этой папки (относительный путь, как раньше делали .bat). На Linux проверка проходит и без исправления;
# ловит ошибку она на Windows (задача win10 workflow windows — настоящая Windows) и под Wine.
# Запуск: cmake -DAPP=<build_next> -DDIR=<каталог сборки> [-DEMU=wine] -P BnUtf8PathTest.cmake
foreach(v APP DIR)
  if(NOT ${v})
    message(FATAL_ERROR "${v} is not set")
  endif()
endforeach()
set(D "${DIR}/utf8 тест папка")
set(E "${DIR}/utf8_empty_cwd")
file(REMOVE_RECURSE "${D}" "${E}")
file(MAKE_DIRECTORY "${D}/mods" "${E}")
get_filename_component(app_name "${APP}" NAME)
file(COPY "${APP}" DESTINATION "${D}")
file(COPY "${DIR}/mods/strider" DESTINATION "${D}/mods")
file(COPY "${DIR}/slice.journal" DESTINATION "${D}")
set(fail "")
foreach(cwd "${E}" "${D}")
  execute_process(COMMAND ${EMU} "${D}/${app_name}" --headless --content none --switch-test strider,build,title
                  WORKING_DIRECTORY "${cwd}" RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  string(REGEX MATCHALL "\\[bn\\] (session [0-9]+: [a-z]+|mod [^\n]*|switch-test: [^\n]*|[^\n]*could not start[^\n]*)" lines "${out}")
  foreach(l IN LISTS lines)
    message(STATUS "${l}")
  endforeach()
  if(NOT rc EQUAL 0 OR out MATCHES "could not start" OR NOT out MATCHES "session 2: strider.*strider 3.*session 3: build.*switch-test: done")
    list(APPEND fail "cwd ${cwd}: rc ${rc}")
    message(STATUS "--- output ---\n${out}\n${err}")
  endif()
endforeach()
if(fail)
  message(FATAL_ERROR "utf8 path test failed: ${fail}")
endif()
message(STATUS "utf8 path: the Strider mod and the self-building level start from a folder with Cyrillic letters")
