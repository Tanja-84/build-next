# BnSettingsTest.cmake — приёмка M11.2 в CTest: файл настроек в приложении.
#
# 1. Файла нет — игра пишет умолчания (с клавишами, как до M11.2).
# 2. Файл, поправленный руками: вид при запуске, переназначенная клавиша, незнакомая строка, клавиша,
#    которую назначать нельзя. Игра идёт, предупреждения — в журнале, файл не переписан (ничего не
#    менялось клавишами), правки на месте.
# Запуск: cmake -DAPP=<build_next> -DDIR=<каталог> [-DEMU=wine] -P BnSettingsTest.cmake
foreach(v APP DIR)
  if(NOT ${v})
    message(FATAL_ERROR "${v} is not set")
  endif()
endforeach()
set(D "${DIR}/settings_test")
file(REMOVE_RECURSE "${D}")
file(MAKE_DIRECTORY "${D}")
set(fail "")
execute_process(COMMAND ${EMU} "${APP}" --headless --seconds 1 --config "${D}/settings.cfg" --log "${D}/a.log"
                RESULT_VARIABLE rc_a OUTPUT_QUIET ERROR_VARIABLE err_a)
if(NOT EXISTS "${D}/settings.cfg")
  list(APPEND fail "the defaults were not written")
else()
  file(READ "${D}/settings.cfg" def)
  foreach(re "renderer = classic" "bind forward +=  *W, UP" "bind fire +=  *MOUSE1, CTRL[^,]" "bind kick +=  *F[^0-9A-Z,]" "bind reload +=  *R[^A-Z,]" "bind quick_save +=  *F6"
             "bind quick_load +=  *F7" "bind weapon_next +=  *Q, WHEELUP, WHEELDOWN")
    if(NOT def MATCHES "${re}")
      list(APPEND fail "defaults: no '${re}'")
    endif()
  endforeach()
endif()
file(WRITE "${D}/settings.cfg" "# edited by hand\nrenderer = truecolor\nbind quick_save = K\nfoo = 1\nbind jump = esc, space\n")
execute_process(COMMAND ${EMU} "${APP}" --headless --seconds 1 --config "${D}/settings.cfg" --log "${D}/b.log"
                RESULT_VARIABLE rc_b OUTPUT_QUIET ERROR_VARIABLE err_b)
file(READ "${D}/b.log" b)
file(STRINGS "${D}/b.log" lines REGEX "\\[bn\\] settings")
foreach(l IN LISTS lines)
  message(STATUS "${l}")
endforeach()
if(NOT b MATCHES "settings: [^\n]*settings.cfg, renderer truecolor, 2 warning\\(s\\)")
  list(APPEND fail "edited file: renderer or warnings")
endif()
if(NOT b MATCHES "unknown setting 'foo' \\(kept\\)" OR NOT b MATCHES "key 'esc' cannot be bound \\(jump\\)")
  list(APPEND fail "edited file: warning texts")
endif()
file(READ "${D}/settings.cfg" after)
if(NOT after MATCHES "^# edited by hand\nrenderer = truecolor\nbind quick_save = K\nfoo = 1\n")
  list(APPEND fail "the hand-edited file was rewritten")
endif()
if(NOT rc_a EQUAL 0 OR NOT rc_b EQUAL 0)
  list(APPEND fail "exit codes ${rc_a} ${rc_b}")
endif()
if(fail)
  message(FATAL_ERROR "settings test failed: ${fail}\n${err_a}${err_b}")
endif()
message(STATUS "settings: defaults written; hand-edited file read with 2 warnings and left as is")
