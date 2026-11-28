# BnEmbedRun.cmake — скрипт для bn_embed_text (cmake -P). Параметры: IN, OUT, SYMBOL.
file(READ "${IN}" _txt)
string(REPLACE "\\" "\\\\" _txt "${_txt}")
string(REPLACE "\"" "\\\"" _txt "${_txt}")
string(REPLACE "\r" "" _txt "${_txt}")
string(REPLACE "\n" "\\n\"\n    \"" _txt "${_txt}")
get_filename_component(_name "${IN}" NAME)
file(WRITE "${OUT}"
  "/* СГЕНЕРИРОВАНО cmake/BnEmbedRun.cmake из ${_name} — не редактировать. */\n"
  "const char ${SYMBOL}[] =\n    \"${_txt}\";\n")
