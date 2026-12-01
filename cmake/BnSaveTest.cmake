# BnSaveTest.cmake — приёмка M11.1 в CTest: сохранение и загрузка в приложении.
#
# 1. Бот играет «срез» (--walkthrough --takeover), ввод пишется в демо, после тика 200 — быстрое
#    сохранение (--save-at 200) в DIR/quick.bnsave.
# 2. Второй процесс начинает с сохранения (--load) и проигрывает то же демо с тика 200.
# Проходит, если на последнем тике демо хэш состояния тот же, что в конце записи.
# Запуск: cmake -DAPP=<build_next> -DDIR=<каталог> [-DEMU=wine] -P BnSaveTest.cmake
foreach(v APP DIR)
  if(NOT ${v})
    message(FATAL_ERROR "${v} is not set")
  endif()
endforeach()
set(D "${DIR}/save_test")
file(REMOVE_RECURSE "${D}")
file(MAKE_DIRECTORY "${D}")
execute_process(
  COMMAND ${EMU} "${APP}" --headless --seconds 6 --walkthrough --takeover --record "${D}/a.bndemo"
          --save-at 200 --save-dir "${D}" --log "${D}/a.log"
  RESULT_VARIABLE rc_a OUTPUT_QUIET ERROR_VARIABLE err_a)
execute_process(
  COMMAND ${EMU} "${APP}" --headless --seconds 5 --load "${D}/quick.bnsave" --play "${D}/a.bndemo" --log "${D}/b.log"
  RESULT_VARIABLE rc_b OUTPUT_QUIET ERROR_VARIABLE err_b)
set(fail "")
foreach(f a b)
  if(EXISTS "${D}/${f}.log")
    file(STRINGS "${D}/${f}.log" lines REGEX "\\[bn\\] (save|load|done|demo)")
    foreach(l IN LISTS lines)
      message(STATUS "${f}: ${l}")
    endforeach()
  endif()
endforeach()
if(NOT rc_a EQUAL 0 OR NOT rc_b EQUAL 0)
  list(APPEND fail "exit codes ${rc_a} ${rc_b}")
endif()
file(READ "${D}/a.log" a)
file(READ "${D}/b.log" b)
if(NOT a MATCHES "save: tick 200 -> [^\n]*sim hash (0x[0-9a-f]+)")
  list(APPEND fail "no save at tick 200")
endif()
set(saved "${CMAKE_MATCH_1}")
if(NOT b MATCHES "load: [^\n]*tick 200, 1 player\\(s\\), sim hash ${saved}")
  list(APPEND fail "the load did not restore the saved state (${saved})")
endif()
if(NOT a MATCHES "done: ticks=([0-9]+) [^\n]* hash=(0x[0-9a-f]+)")
  list(APPEND fail "recording: no final hash")
endif()
set(ticks "${CMAKE_MATCH_1}")
set(final "${CMAKE_MATCH_2}")
if(NOT b MATCHES "demo end: tick ${ticks}, sim hash ${final}")
  list(APPEND fail "after the load the demo ended differently (expected tick ${ticks}, hash ${final})")
endif()
if(fail)
  message(FATAL_ERROR "save test failed: ${fail}\n${err_a}${err_b}")
endif()
message(STATUS "save/load: saved at tick 200, loaded, demo to tick ${ticks} - same state ${final}")
