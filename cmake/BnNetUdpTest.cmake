# BnNetUdpTest.cmake — приёмка M10.3 в CTest: хост и два клиента (три процесса build_next) на этом
# компьютере по UDP (127.0.0.1), без окна, игроки — боты (--net-bot), у второго клиента теряется 10 %
# датаграмм. Проходит, если каждый процесс завершился с кодом 0 (игра началась, связь с хостом не
# терялась, рассинхронизации нет) и хост насчитал сверки хэшей без расхождений.
# Запуск: cmake -DAPP=<build_next> -DPORT=<порт> -DDIR=<каталог логов> [-DEMU=wine] -P BnNetUdpTest.cmake
foreach(v APP PORT DIR)
  if(NOT ${v})
    message(FATAL_ERROR "${v} is not set")
  endif()
endforeach()
file(REMOVE "${DIR}/udp_host.log" "${DIR}/udp_c1.log" "${DIR}/udp_c2.log")
# процессы конвейера запускаются одновременно; клиенты повторяют приветствие, пока хост не ответит
execute_process(
  COMMAND ${EMU} "${APP}" --headless --seconds 12 --host 3 --port ${PORT} --net-bot --log "${DIR}/udp_host.log"
  COMMAND ${EMU} "${APP}" --headless --seconds 12 --join 127.0.0.1:${PORT} --net-bot --log "${DIR}/udp_c1.log"
  COMMAND ${EMU} "${APP}" --headless --seconds 12 --join 127.0.0.1:${PORT} --net-bot --net-loss 100
          --log "${DIR}/udp_c2.log"
  RESULTS_VARIABLE codes
  OUTPUT_QUIET
  ERROR_VARIABLE err)
set(fail "")
foreach(f host c1 c2)
  if(EXISTS "${DIR}/udp_${f}.log")
    file(STRINGS "${DIR}/udp_${f}.log" lines REGEX "\\[bn\\] net")
    foreach(l IN LISTS lines)
      message(STATUS "${f}: ${l}")
    endforeach()
  else()
    list(APPEND fail "${f}: no log")
  endif()
endforeach()
if(NOT "${codes}" STREQUAL "0;0;0")
  list(APPEND fail "exit codes ${codes}")
endif()
file(READ "${DIR}/udp_host.log" host)
if(NOT host MATCHES "host checks ok [1-9][0-9]*, desync none")
  list(APPEND fail "host: no hash checks or a desync")
endif()
if(fail)
  message(FATAL_ERROR "UDP test failed: ${fail}\n${err}")
endif()
message(STATUS "UDP: 3 processes, no desync")
