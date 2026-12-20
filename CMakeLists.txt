# Build-Next — корневой CMake. Одна сборка для native (gcc/clang/MSVC) и web (emcmake).
# Быстрый старт — HANDBOOK §8 или:
#   cmake --workflow --preset native     # configure + build + test (native debug)
#   cmake --workflow --preset web        # то же для WebAssembly (нужен EMSDK)
cmake_minimum_required(VERSION 3.25)
project(BuildNext VERSION 0.1.0 DESCRIPTION "Build-class retro engine" LANGUAGES C)

# Стандарт C11 без GNU-расширений задаётся на НАШИ цели в bn_apply_flags (cmake/BnCompilerFlags.cmake),
# а не глобально: зависимости (SDL3 под Emscripten использует EM_ASM) собираются со своими настройками.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

include(BnCompilerFlags)
include(BnEmbed)
include(BnEmbedScripts)

option(BN_BUILD_APP   "Build the SDL3 application (SDL3 берётся из системы или FetchContent)" ON)
option(BN_BUILD_TESTS "Build unit tests" ON)

set(BN_GEN_DIR "${CMAKE_BINARY_DIR}/gen")
file(MAKE_DIRECTORY "${BN_GEN_DIR}")

# ---------------------------------------------------------------------------
# Генератор таблицы синусов (ADR-0004): собирается и запускается при сборке.
# В web-сборке он компилируется в JS и исполняется через node (эмулятор Emscripten).
# ---------------------------------------------------------------------------
add_executable(bn_sintab_gen tools/sintab_gen/sintab_gen.c src/core/bn_sintab_gen.c src/core/bn_hash.c)
target_include_directories(bn_sintab_gen PRIVATE src)
bn_apply_flags(bn_sintab_gen)
if(EMSCRIPTEN)
  target_link_options(bn_sintab_gen PRIVATE -sENVIRONMENT=node -sNODERAWFS=1 -sEXIT_RUNTIME=1)
endif()
add_custom_command(
  OUTPUT "${BN_GEN_DIR}/bn_sintab_data.c"
  COMMAND ${CMAKE_CROSSCOMPILING_EMULATOR} $<TARGET_FILE:bn_sintab_gen> "${BN_GEN_DIR}/bn_sintab_data.c"
  DEPENDS bn_sintab_gen
  COMMENT "Generating sine table (ADR-0004)"
  VERBATIM)

# ---------------------------------------------------------------------------
# Детерминированное ядро и симуляция: без float, без системных вызовов (HANDBOOK §6).
# ---------------------------------------------------------------------------
add_library(bn_core STATIC
  src/core/bn_atan.c
  src/core/bn_buf.c
  src/core/bn_clock.c
  src/core/bn_hash.c
  src/core/bn_interp.c
  src/core/bn_keys.c
  src/core/bn_pacer.c
  src/core/bn_rng.c
  src/core/bn_sintab_gen.c
  "${BN_GEN_DIR}/bn_sintab_data.c")
target_include_directories(bn_core PUBLIC src)
bn_apply_flags(bn_core)
bn_apply_sanitizers(bn_core)

# Lua 5.4.7 (MIT; ADR-0008): детерминированный целочисленный режим, правки помечены BN-PATCH —
# third_party/lua-5.4.7/README.BN.md. Сторонний код: без наших строгих флагов (bn_apply_flags).
file(GLOB BN_LUA_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/third_party/lua-5.4.7/src/*.c)
add_library(bn_lua STATIC ${BN_LUA_SOURCES})
target_include_directories(bn_lua PUBLIC third_party/lua-5.4.7/src)
set_target_properties(bn_lua PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON)
if(UNIX AND NOT EMSCRIPTEN)
  target_link_libraries(bn_lua PUBLIC m)
endif()

# Сценарии (M6): детерминированная VM поверх Lua. Код проверяется sim_purity.
add_library(bn_script STATIC src/script/vm.c)
target_link_libraries(bn_script PUBLIC bn_lua bn_core)
bn_apply_flags(bn_script)

# Редактор карт (M7): операции над миром с инвариантами, отмена; интерфейс — editor/edui.
# Целочисленный (проверяется sim_purity): одни и те же действия дают одну и ту же карту на native и wasm.
# M11.2: настройки игрока и переназначение клавиш (без ОС: файл читает приложение)
add_library(bn_config STATIC src/config/bind.c src/config/settings.c)
target_link_libraries(bn_config PUBLIC bn_core)
bn_apply_flags(bn_config)
bn_apply_sanitizers(bn_config)

add_library(bn_editor STATIC src/editor/edit.c)
target_link_libraries(bn_editor PUBLIC bn_world bn_core)
bn_apply_flags(bn_editor)
bn_apply_sanitizers(bn_editor)

# Звук (M5): микшер, синтез звуков и музыки. Целочисленный (проверяется sim_purity), без SDL.
add_library(bn_audio STATIC src/audio/sfx.c src/audio/mixer.c src/audio/soundpack.c)
target_link_libraries(bn_audio PUBLIC bn_core)
bn_apply_flags(bn_audio)

# Сценарии игры (M6, ADR-0008): по порядку — оружие и патроны, предметы, враги.
set(BN_GAME_SCRIPTS
  ${CMAKE_CURRENT_SOURCE_DIR}/game/scripts/weapons.lua
  ${CMAKE_CURRENT_SOURCE_DIR}/game/scripts/items.lua
  ${CMAKE_CURRENT_SOURCE_DIR}/game/scripts/enemies.lua)
bn_embed_scripts("${BN_GEN_DIR}/bn_game_scripts.c" ${BN_GAME_SCRIPTS})

add_library(bn_sim STATIC src/sim/bn_sim.c src/sim/bn_player.c src/sim/bn_demo.c
            src/sim/game.c src/sim/effects.c src/sim/actors.c src/sim/weapons.c src/sim/grab.c src/sim/bn_walk.c
            src/sim/scripts.c src/sim/save.c "${BN_GEN_DIR}/bn_game_scripts.c")
target_link_libraries(bn_sim PUBLIC bn_world bn_script bn_core)
bn_apply_flags(bn_sim)
bn_apply_sanitizers(bn_sim)

# Сеть (M10, ADR-0007, ADR-0015): протокол, сессии хоста и клиента, имитатор сети. Чистая, как
# симуляция (проверяется sim_purity): без часов и сокетов — время и датаграммы даёт приложение.
add_library(bn_net STATIC src/net/net.c src/net/netsim.c src/net/ws.c)
target_link_libraries(bn_net PUBLIC bn_core)
bn_apply_flags(bn_net)
bn_apply_sanitizers(bn_net)

# Мир и карты (M1): структуры, списки спрайтов, геометрия, BNMAP, MAP v7, валидатор.
add_library(bn_world STATIC
  src/world/world.c
  src/world/geom.c
  src/world/map_builder.c
  src/world/testmaps.c
  src/world/testmap_zoo.c
  src/world/testmap_slice.c
  src/world/testmap_portals.c
  src/world/map_validate.c
  src/world/map_bnmap.c
  src/world/map_v7.c
  src/world/clip.c
  src/world/ray.c
  src/world/portal.c)
target_link_libraries(bn_world PUBLIC bn_core)
bn_apply_flags(bn_world)
bn_apply_sanitizers(bn_world)

# Фронтенд видимости (M2): общий для SW8 и будущего GPU-бэкенда (spec v2 §4.1).
add_library(bn_vis STATIC
  src/render/vis/vis.c)
target_link_libraries(bn_vis PUBLIC bn_world bn_core)
bn_apply_flags(bn_vis)
bn_apply_sanitizers(bn_vis)

# M9 (ADR-0010): геометрия GPU-бэкенда на CPU — триангуляция секторов, таблица плоскостей, части
# стен. Целочисленная (проверяется sim_purity): сетка одинакова на native и wasm.
add_library(bn_mesh STATIC
  src/render/mesh/tri.c
  src/render/mesh/mesh.c
  src/render/mesh/vox_mesh.c)
target_link_libraries(bn_mesh PUBLIC bn_sw8 bn_world bn_core)
bn_apply_flags(bn_mesh)
bn_apply_sanitizers(bn_mesh)

# Программный рендер SW8: только CPU, тестируется побайтно (ADR-0005).
add_library(bn_sw8 STATIC
  src/render/palette.c
  src/render/sw8/sw8_testcard.c
  src/render/sw8/sw8_font.c
  src/render/sw8/sw8_map2d.c
  src/render/sw8/sw8_pal.c
  src/render/sw8/sw8_tiles.c
  src/render/sw8/sw8_tiles_m5.c
  src/render/sw8/sw8_tilepack.c
  src/render/sw8/sw8_render.c
  src/render/sw8/sw8_masks.c
  src/render/sw8/sw8_vox.c
  src/render/sw8/sw8_voxgen.c
  src/render/sw8/sw8_voxdraw.c
  src/render/sw8/sw8_hud.c
  src/render/sw8/sw8_water.c)
target_link_libraries(bn_sw8 PUBLIC bn_vis bn_world bn_core)
bn_apply_flags(bn_sw8)
bn_apply_sanitizers(bn_sw8)

# M11.3: меню игры по Esc (без ОС: навигация, настройки, клавиши, рисование в кадр SW8)
# M15.4 (DEVLOG #057): оформление мира — частицы и следы попаданий, кровь (вне симуляции, целочисленное)
add_library(bn_fx STATIC src/fx/wfx.c)
target_link_libraries(bn_fx PUBLIC bn_sim bn_sw8 bn_world bn_core)
bn_apply_flags(bn_fx)
bn_apply_sanitizers(bn_fx)

add_library(bn_menu STATIC src/ui/menu.c src/ui/modes.c src/ui/captions.c)
target_link_libraries(bn_menu PUBLIC bn_config bn_sw8 bn_core)
bn_apply_flags(bn_menu)
bn_apply_sanitizers(bn_menu)

# Интерфейс редактора (M7): 2D/3D, ввод, оверлеи, панель свойств, журнал. Без SDL, целочисленный.
add_library(bn_edui STATIC src/editor/edui.c src/editor/edui_help_ru.c src/editor/tutor.c src/editor/tutor_lessons.c)   # M14: «Мастерская» (ADR-0022)
target_link_libraries(bn_edui PUBLIC bn_editor bn_sw8 bn_vis bn_world bn_core)
bn_apply_flags(bn_edui)
bn_apply_sanitizers(bn_edui)

# Приёмка M7: «робот-пользователь» собирает тестовую карту через интерфейс редактора, edmacro
# пишет его журнал действий (slice.journal рядом с build_next — для ?edit=new&macro=slice.journal).
add_library(bn_edrobot STATIC tools/edmacro/edrobot.c)
target_include_directories(bn_edrobot PUBLIC tools/edmacro)
target_link_libraries(bn_edrobot PUBLIC bn_edui)
bn_apply_flags(bn_edrobot)
bn_apply_sanitizers(bn_edrobot)
add_executable(edmacro tools/edmacro/edmacro.c)
target_link_libraries(edmacro PRIVATE bn_edrobot)
bn_apply_flags(edmacro)
bn_apply_sanitizers(edmacro)
if(EMSCRIPTEN)
  target_link_options(edmacro PRIVATE -sENVIRONMENT=node -sNODERAWFS=1 -sEXIT_RUNTIME=1 -sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=1MB)
elseif(NOT MSVC)
  target_link_libraries(edmacro PRIVATE m)
endif()
add_custom_command(
  OUTPUT "${CMAKE_BINARY_DIR}/slice.journal"
  COMMAND ${CMAKE_CROSSCOMPILING_EMULATOR} $<TARGET_FILE:edmacro> slice "${CMAKE_BINARY_DIR}/slice.journal"
  DEPENDS edmacro
  COMMENT "edmacro: slice.journal (the slice built through the editor UI)")
add_custom_target(edmacro_slice ALL DEPENDS "${CMAKE_BINARY_DIR}/slice.journal")

# Инструмент карт (M1): info/validate/dump/import/export/gen. В web-сборке — для node.
add_executable(bnmaptool tools/bnmaptool/bnmaptool.c)
target_link_libraries(bnmaptool PRIVATE bn_world bn_core)
bn_apply_flags(bnmaptool)
bn_apply_sanitizers(bnmaptool)
if(EMSCRIPTEN)
  target_link_options(bnmaptool PRIVATE -sENVIRONMENT=node -sNODERAWFS=1 -sEXIT_RUNTIME=1 -sALLOW_MEMORY_GROWTH=1)
endif()

# Палитра и таблицы SW8 в файл .bnpal и картинку-образец (M3).
# Конвейер контента (M6): TGA, OBJ/MTL, запекание спрайтов — целочисленно (проверяется sim_purity).
add_library(bn_content STATIC tools/content/tga.c tools/content/obj.c tools/content/bake.c tools/content/io.c)
target_include_directories(bn_content PUBLIC tools/content)
target_link_libraries(bn_content PUBLIC bn_sw8 bn_core)
bn_apply_flags(bn_content)
bn_apply_sanitizers(bn_content)

foreach(tool tilepack spritebake)
  add_executable(${tool} tools/${tool}/${tool}.c)
  target_link_libraries(${tool} PRIVATE bn_content bn_sw8 bn_core)
  bn_apply_flags(${tool})
  bn_apply_sanitizers(${tool})
  if(EMSCRIPTEN)
    target_link_options(${tool} PRIVATE -sENVIRONMENT=node -sNODERAWFS=1 -sEXIT_RUNTIME=1 -sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=1MB)
  endif()
endforeach()

# ADR-0019: пакеты звуков BNSOUNDS из WAV (звуки и музыка из файлов, декодированные заранее)
add_executable(soundpack tools/soundpack/soundpack.c)
target_link_libraries(soundpack PRIVATE bn_content bn_audio bn_core)
bn_apply_flags(soundpack)
bn_apply_sanitizers(soundpack)
if(EMSCRIPTEN)
  target_link_options(soundpack PRIVATE -sENVIRONMENT=node -sNODERAWFS=1 -sEXIT_RUNTIME=1 -sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=1MB)
endif()

# Базовый контент игры (ADR-0018, ADR-0019): тайлы, звуки и музыка из склада assets/library, подготовленные
# скриптом game/content/src/make_content.py (картинки TGA, WAV и манифесты лежат в репозитории), собираются
# штатными инструментами в <build>/content: base.bntiles (tilepack) и base.bnsounds (soundpack). Музыка —
# готовые пакеты musicN.bnsounds (их собирает тот же soundpack в make_sounds.py: WAV музыки — ~18 МБ) и
# состав content.txt копируются рядом. Игра грузит всё поверх процедурных тайлов и синтезированных звуков
# (--content; без каталога — только процедурные).
set(BN_CONTENT_SRC "${CMAKE_CURRENT_SOURCE_DIR}/game/content")
set(BN_CONTENT_OUT "${CMAKE_BINARY_DIR}/content")
file(GLOB bn_content_art CONFIGURE_DEPENDS "${BN_CONTENT_SRC}/art/*.tga")
file(GLOB bn_content_wav CONFIGURE_DEPENDS "${BN_CONTENT_SRC}/sounds/*.wav")
file(GLOB bn_content_music RELATIVE "${BN_CONTENT_SRC}" CONFIGURE_DEPENDS "${BN_CONTENT_SRC}/music*.bnsounds")
set(bn_content_copied content.txt ${bn_content_music})          # готовые файлы: как есть, в <build>/content
set(bn_content_copied_out)
foreach(f IN LISTS bn_content_copied)
  add_custom_command(
    OUTPUT "${BN_CONTENT_OUT}/${f}"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${BN_CONTENT_OUT}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${BN_CONTENT_SRC}/${f}" "${BN_CONTENT_OUT}/${f}"
    DEPENDS "${BN_CONTENT_SRC}/${f}"
    COMMENT "Content: ${f}")
  list(APPEND bn_content_copied_out "${BN_CONTENT_OUT}/${f}")
endforeach()
add_custom_command(
  OUTPUT "${BN_CONTENT_OUT}/base.bntiles"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${BN_CONTENT_OUT}"
  COMMAND ${CMAKE_CROSSCOMPILING_EMULATOR} $<TARGET_FILE:tilepack> build "${BN_CONTENT_OUT}/base.bntiles" "${BN_CONTENT_SRC}/base.tiles" --lz
  DEPENDS tilepack "${BN_CONTENT_SRC}/base.tiles" ${bn_content_art}
  COMMENT "Content: base.bntiles (tilepack)")
add_custom_command(
  OUTPUT "${BN_CONTENT_OUT}/base.bnsounds"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${BN_CONTENT_OUT}"
  COMMAND ${CMAKE_CROSSCOMPILING_EMULATOR} $<TARGET_FILE:soundpack> build "${BN_CONTENT_OUT}/base.bnsounds" "${BN_CONTENT_SRC}/base.sounds"
  DEPENDS soundpack "${BN_CONTENT_SRC}/base.sounds" ${bn_content_wav}
  COMMENT "Content: base.bnsounds (soundpack)")
# M15 (ADR-0023, DEVLOG #056): пак автора ROOFRUN — кадры (пистолет в руках, нога пинка, руки толчка, зомби) и
# звуки, подготовленные game/content/src/roofrun/ (rr_game.py, rr_tiles.py, rr_sounds.py); грузятся после базы.
# DEVLOG #058: стволы пака (art/roofrun/guns, rr_guns.py + rr_gtiles.py) и их предметы (art/roofrun/items, rr_items.py);
# пакет сжат LZ (--lz: 6,9 → ~2,6 МБ); взрыв — art/roofrun/boom (rr_boom.py). DEVLOG #059: герой (art/roofrun/hero,
# rr_hero.py + rr_htiles.py), зомби пяти видов (art/roofrun, rr_zombie.py + rr_ztiles.py)
file(GLOB bn_roofrun_art CONFIGURE_DEPENDS "${BN_CONTENT_SRC}/art/roofrun/*.tga" "${BN_CONTENT_SRC}/art/roofrun/guns/*.tga"
     "${BN_CONTENT_SRC}/art/roofrun/items/*.tga" "${BN_CONTENT_SRC}/art/roofrun/boom/*.tga"
     "${BN_CONTENT_SRC}/art/roofrun/hero/*.tga")
file(GLOB bn_roofrun_wav CONFIGURE_DEPENDS "${BN_CONTENT_SRC}/sounds/roofrun/*.wav")
add_custom_command(
  OUTPUT "${BN_CONTENT_OUT}/roofrun.bntiles"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${BN_CONTENT_OUT}"
  COMMAND ${CMAKE_CROSSCOMPILING_EMULATOR} $<TARGET_FILE:tilepack> build "${BN_CONTENT_OUT}/roofrun.bntiles" "${BN_CONTENT_SRC}/roofrun.tiles" --rle --lz
  DEPENDS tilepack "${BN_CONTENT_SRC}/roofrun.tiles" ${bn_roofrun_art}
  COMMENT "Content: roofrun.bntiles (tilepack)")
add_custom_command(
  OUTPUT "${BN_CONTENT_OUT}/roofrun.bnsounds"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${BN_CONTENT_OUT}"
  COMMAND ${CMAKE_CROSSCOMPILING_EMULATOR} $<TARGET_FILE:soundpack> build "${BN_CONTENT_OUT}/roofrun.bnsounds" "${BN_CONTENT_SRC}/roofrun.sounds"
  DEPENDS soundpack "${BN_CONTENT_SRC}/roofrun.sounds" ${bn_roofrun_wav}
  COMMENT "Content: roofrun.bnsounds (soundpack)")
add_custom_target(game_content ALL DEPENDS "${BN_CONTENT_OUT}/base.bntiles" "${BN_CONTENT_OUT}/base.bnsounds"
                  "${BN_CONTENT_OUT}/roofrun.bntiles" "${BN_CONTENT_OUT}/roofrun.bnsounds" ${bn_content_copied_out})

# Мод-пример «Шагоход» (M6): новый враг без пересборки движка. Мод собирается штатными
# инструментами (spritebake — тайлы из модели, bnmaptool — карта среза с шагоходами) в
# <build>/mods/strider; движок его только читает (--mod, в браузере ?mod=strider).
set(BN_MOD_SRC "${CMAKE_CURRENT_SOURCE_DIR}/mods/strider")
set(BN_MOD_OUT "${CMAKE_BINARY_DIR}/mods/strider")
add_custom_command(
  OUTPUT "${BN_MOD_OUT}/strider.bntiles"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${BN_MOD_OUT}"
  COMMAND ${CMAKE_CROSSCOMPILING_EMULATOR} $<TARGET_FILE:spritebake> "${BN_MOD_SRC}/strider.obj"
          --object walk_a:8 --object walk_b:8 --object fire:8 --object pain:1
          --object die1:1 --object die2:1 --object die3:1 --size 64 --pic 1000 --pack "${BN_MOD_OUT}/strider.bntiles"
  DEPENDS spritebake "${BN_MOD_SRC}/strider.obj" "${BN_MOD_SRC}/strider.mtl"
  COMMENT "Mod strider: baking sprites"
  VERBATIM)
add_custom_command(
  OUTPUT "${BN_MOD_OUT}/strider_slice.bnmap"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${BN_MOD_OUT}"
  COMMAND ${CMAKE_CROSSCOMPILING_EMULATOR} $<TARGET_FILE:bnmaptool> gen slice "${BN_MOD_OUT}/slice.bnmap"
  COMMAND ${CMAKE_CROSSCOMPILING_EMULATOR} $<TARGET_FILE:bnmaptool> sprite "${BN_MOD_OUT}/slice.bnmap" "${BN_MOD_OUT}/strider_slice.bnmap"
          1000:1600:-5500:512:48 1000:4400:-5200:1024:48 1000:2300:-8300:512:48
  COMMAND ${CMAKE_COMMAND} -E rm -f "${BN_MOD_OUT}/slice.bnmap"
  DEPENDS bnmaptool
  COMMENT "Mod strider: slice map with striders"
  VERBATIM)
add_custom_command(
  OUTPUT "${BN_MOD_OUT}/mod.txt" "${BN_MOD_OUT}/strider.lua"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${BN_MOD_OUT}"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${BN_MOD_SRC}/mod.txt" "${BN_MOD_SRC}/strider.lua" "${BN_MOD_OUT}"
  DEPENDS "${BN_MOD_SRC}/mod.txt" "${BN_MOD_SRC}/strider.lua"
  COMMENT "Mod strider: scripts"
  VERBATIM)
add_custom_target(mod_strider ALL DEPENDS "${BN_MOD_OUT}/strider.bntiles" "${BN_MOD_OUT}/strider_slice.bnmap"
                  "${BN_MOD_OUT}/mod.txt" "${BN_MOD_OUT}/strider.lua")

add_executable(palgen tools/palgen/palgen.c)
target_link_libraries(palgen PRIVATE bn_sw8 bn_core)
bn_apply_flags(palgen)
bn_apply_sanitizers(palgen)
if(EMSCRIPTEN)
  target_link_options(palgen PRIVATE -sENVIRONMENT=node -sNODERAWFS=1 -sEXIT_RUNTIME=1 -sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=1MB)
endif()

# Замер 3D-рендера SW8 и выгрузка кадров (M2).
add_executable(renderbench tools/renderbench/renderbench.c)
target_link_libraries(renderbench PRIVATE bn_sw8 bn_vis bn_world bn_core)
bn_apply_flags(renderbench)
bn_apply_sanitizers(renderbench)
if(EMSCRIPTEN)
  target_link_options(renderbench PRIVATE -sENVIRONMENT=node -sNODERAWFS=1 -sEXIT_RUNTIME=1 -sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=1MB)
endif()

# ---------------------------------------------------------------------------
# Приложение: платформа SDL3 + вывод через OpenGL 3.3 core / WebGL2.
# ---------------------------------------------------------------------------
if(BN_BUILD_APP)
  include(BnSDL3)

  bn_embed_text("${BN_GEN_DIR}/bn_shader_present_vert.c" bn_shader_present_vert "${CMAKE_CURRENT_SOURCE_DIR}/shaders/present.vert")
  bn_embed_text("${BN_GEN_DIR}/bn_shader_present_frag.c" bn_shader_present_frag "${CMAKE_CURRENT_SOURCE_DIR}/shaders/present.frag")
  # M9 (ADR-0010): GPU-бэкенд «Millennium» — шейдеры мира
  bn_embed_text("${BN_GEN_DIR}/bn_shader_world_vert.c" bn_shader_world_vert "${CMAKE_CURRENT_SOURCE_DIR}/shaders/gl/world.vert")
  bn_embed_text("${BN_GEN_DIR}/bn_shader_world_frag.c" bn_shader_world_frag "${CMAKE_CURRENT_SOURCE_DIR}/shaders/gl/world.frag")
  # M9.4 (ADR-0011): карта владельцев пикселей из отрезков SW8
  bn_embed_text("${BN_GEN_DIR}/bn_shader_owner_vert.c" bn_shader_owner_vert "${CMAKE_CURRENT_SOURCE_DIR}/shaders/gl/owner.vert")
  bn_embed_text("${BN_GEN_DIR}/bn_shader_owner_frag.c" bn_shader_owner_frag "${CMAKE_CURRENT_SOURCE_DIR}/shaders/gl/owner.frag")
  # M9.5: true color — постобработка (тон, sRGB)
  bn_embed_text("${BN_GEN_DIR}/bn_shader_post_vert.c" bn_shader_post_vert "${CMAKE_CURRENT_SOURCE_DIR}/shaders/gl/post.vert")
  bn_embed_text("${BN_GEN_DIR}/bn_shader_post_frag.c" bn_shader_post_frag "${CMAKE_CURRENT_SOURCE_DIR}/shaders/gl/post.frag")
  bn_embed_text("${BN_GEN_DIR}/bn_shader_bloom_frag.c" bn_shader_bloom_frag "${CMAKE_CURRENT_SOURCE_DIR}/shaders/gl/bloom.frag")
  bn_embed_text("${BN_GEN_DIR}/bn_shader_shadow_frag.c" bn_shader_shadow_frag "${CMAKE_CURRENT_SOURCE_DIR}/shaders/gl/shadow.frag")

  # GL-слой: вывод кадра (present) и GPU-бэкенд (src/render/gl). Float разрешён только здесь.
  add_library(bn_present STATIC
    src/render/bn_gl.c
    src/render/present.c
    src/render/gl/gpu.c
    "${BN_GEN_DIR}/bn_shader_present_vert.c"
    "${BN_GEN_DIR}/bn_shader_present_frag.c"
    "${BN_GEN_DIR}/bn_shader_world_vert.c"
    "${BN_GEN_DIR}/bn_shader_world_frag.c"
    "${BN_GEN_DIR}/bn_shader_owner_vert.c"
    "${BN_GEN_DIR}/bn_shader_owner_frag.c"
    "${BN_GEN_DIR}/bn_shader_post_vert.c"
    "${BN_GEN_DIR}/bn_shader_post_frag.c"
    "${BN_GEN_DIR}/bn_shader_bloom_frag.c"
    "${BN_GEN_DIR}/bn_shader_shadow_frag.c")
  target_link_libraries(bn_present PUBLIC bn_mesh bn_sw8 bn_world bn_core)
  bn_apply_flags(bn_present)

  add_executable(build_next
    src/platform/main_loop.c
    src/platform/plat_sdl.c
    src/platform/game_ui.c
    src/platform/fps_overlay.c
    src/platform/net_app.c
    src/platform/net_udp.c
    src/platform/net_ws.c
    src/platform/net_wsc.c
    src/platform/net_tunnel.c
    src/platform/mods.c
    src/platform/fileio.c
    src/platform/edit_app.c
    $<$<BOOL:${EMSCRIPTEN}>:src/platform/plat_web.c>)
  target_link_libraries(build_next PRIVATE bn_present bn_edui bn_editor bn_menu bn_fx bn_sw8 bn_world bn_sim bn_net bn_config bn_audio bn_core ${BN_SDL3_TARGET})
  if(WIN32)
    target_link_libraries(build_next PRIVATE ws2_32)          # M10.3: UDP (Winsock)
  endif()
  if(NOT MSVC AND NOT EMSCRIPTEN)
    target_link_libraries(build_next PRIVATE m)            # M9: PSNR в --gpu-check (log10)
  endif()
  bn_apply_flags(build_next)
  bn_apply_sanitizers(build_next)

  if(EMSCRIPTEN)
    set_target_properties(build_next PROPERTIES SUFFIX ".html")
    target_link_options(build_next PRIVATE
      -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2
      -sSTACK_SIZE=1MB                     # по умолчанию с 3.1.27 всего 64 КБ (ERRATA E-13)
      -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=64MB
      -sENVIRONMENT=web
      -sFORCE_FILESYSTEM=1 "-sEXPORTED_RUNTIME_METHODS=['FS','IDBFS','addRunDependency','removeRunDependency']"   # ?mod=: файлы мода (M6)
      -lidbfs.js                           # IndexedDB: карта редактора (M7), сохранения игры (M11.1)
      -lwebsocket.js                       # M10.4: вход в игру native-хоста по WebSocket
      -sMODULARIZE=1 -sEXPORT_NAME=createBuildNext   # DEVLOG #048: новый экземпляр в той же вкладке (главное меню страницы)
      "--shell-file=${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html")
    set_property(TARGET build_next APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html")
    if(CMAKE_BUILD_TYPE STREQUAL "Debug")
      target_link_options(build_next PRIVATE -sASSERTIONS=2 -gsource-map)
    endif()
    # M11.5: офлайн — манифест PWA, иконки и sw.js (service worker со списком файлов и их SHA-256)
    # рядом со страницей. Моды и журналы не в списке: их service worker кэширует при первой загрузке.
    set(BN_WEB_EXTRA offline.js manifest.webmanifest icon.svg icon-192.png icon-512.png)
    list(TRANSFORM bn_content_copied PREPEND "content/" OUTPUT_VARIABLE bn_web_content)
    set(BN_WEB_FILES build_next.html build_next.js build_next.wasm ${BN_WEB_EXTRA} content/base.bntiles content/base.bnsounds
        ${bn_web_content})
    add_dependencies(build_next game_content)       # ADR-0018/0019: content/ рядом со страницей — в списке sw.js
    # новый контент — новый sw.js (хэши файлов): страница перелинковывается, и POST_BUILD ниже пишет его заново
    set_property(TARGET build_next APPEND PROPERTY LINK_DEPENDS "${BN_CONTENT_OUT}/base.bntiles" "${BN_CONTENT_OUT}/base.bnsounds"
                 ${bn_content_copied_out})
    list(TRANSFORM BN_WEB_EXTRA PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/web/" OUTPUT_VARIABLE bn_web_extra_src)
    string(REPLACE ";" "," bn_web_files_csv "${BN_WEB_FILES}")
    add_custom_command(TARGET build_next POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different ${bn_web_extra_src} "${CMAKE_BINARY_DIR}"
      # M11.6: лицензия (0BSD, ADR-0017) и уведомления сторонних компонентов — рядом со страницей
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE"
              "${CMAKE_CURRENT_SOURCE_DIR}/THIRD-PARTY.md" "${CMAKE_BINARY_DIR}"
      COMMAND ${CMAKE_COMMAND} -DDIR=${CMAKE_BINARY_DIR} -DFILES=${bn_web_files_csv} -DSTART=build_next.html
              -DTEMPLATE=${CMAKE_CURRENT_SOURCE_DIR}/web/sw.js.in -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/BnWebOffline.cmake
      VERBATIM)
    set_property(TARGET build_next APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/web/sw.js.in" ${bn_web_extra_src})
  endif()
endif()

# ---------------------------------------------------------------------------
# Тесты: одни и те же исполняемые файлы нативно и под node (wasm) —
# константы-эталоны в тестах проверяют совпадение native = wasm.
# ---------------------------------------------------------------------------
if(BN_BUILD_TESTS)
  enable_testing()

  add_test(NAME sim_purity
           COMMAND ${CMAKE_COMMAND} -DBN_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}
                   -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/BnSimPurity.cmake)
  # M11.6 (ADR-0001): в своём коде нет чужих уведомлений и лицензий, в репозитории нет данных
  # Build/Duke3D, каждый каталог third_party/ — с LICENSE и в THIRD-PARTY.md.
  add_test(NAME clean_room
           COMMAND ${CMAKE_COMMAND} -DSRC=${CMAKE_CURRENT_SOURCE_DIR} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/BnCleanRoom.cmake)

  foreach(t fixed angle rng clock pacer sim sw8 world geom mapio validate clip ray player replay fx game audio slice script mod pal render content edit edui portal mesh vox net save config menu tutor wfx)
    add_executable(test_${t} tests/unit/test_${t}.c)
    target_include_directories(test_${t} PRIVATE tests src)
    target_link_libraries(test_${t} PRIVATE bn_edrobot bn_edui bn_editor bn_content bn_menu bn_fx bn_sw8 bn_mesh bn_world bn_sim bn_net bn_config bn_audio bn_script bn_core)
    bn_apply_flags(test_${t})
    bn_apply_sanitizers(test_${t})
    if(EMSCRIPTEN)
      target_link_options(test_${t} PRIVATE -sENVIRONMENT=node -sEXIT_RUNTIME=1 -sSTACK_SIZE=1MB -sALLOW_MEMORY_GROWTH=1)
    elseif(NOT MSVC)
      target_link_libraries(test_${t} PRIVATE m)
    endif()
    add_test(NAME unit_${t} COMMAND test_${t})
  endforeach()
  # test_mod читает настоящий мод с диска (mods/strider/strider.lua) — как игра, без пересборки
  target_compile_definitions(test_mod PRIVATE "BN_SOURCE_DIR=\"${CMAKE_CURRENT_SOURCE_DIR}\"")
  if(EMSCRIPTEN)
    target_link_options(test_mod PRIVATE -sNODERAWFS=1)
  endif()

  # M11.5: бюджет загрузки страницы игры — build_next.wasm + build_next.js в gzip (так их отдают
  # GitHub Pages и большинство хостингов). Рост сверх бюджета — осознанное решение с записью в DEVLOG.
  if(BN_BUILD_APP AND EMSCRIPTEN)
    # DEVLOG #060: 680 000 → 720 000 (голоса зомби по видам в синтезе, прицеливание; запас под ближний бой и ползунов)
    set(BN_WEB_GZIP_BUDGET 720000 CACHE STRING "M11.5: download budget of the web game, bytes of gzip (wasm + js)")
    add_test(NAME web_size COMMAND ${CMAKE_COMMAND} -DDIR=${CMAKE_BINARY_DIR} -DFILES=build_next.wasm,build_next.js
             -DBUDGET=${BN_WEB_GZIP_BUDGET} -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/BnWebSize.cmake)
  endif()

  # Критерий приёмки M0 «ровно 60 тиков в секунду» на реальных часах (native, без окна).
  if(BN_BUILD_APP AND NOT EMSCRIPTEN)
    add_test(NAME app_headless_tickrate COMMAND build_next --headless --seconds 3 --expect-tps 60)
    # Приёмка M6: мод с новым врагом подключается без пересборки движка (каталог из сборки мода).
    # ADR-0019: шаги — только оформление (game_ui), бот на срезе слышит свои, чужие и приземление; дорожка
    # музыки — по карте (срез — 0, «Зоопарк» — 3)
    add_test(NAME app_footsteps COMMAND build_next --headless --walkthrough --seconds 40 --content "${BN_CONTENT_OUT}")
    set_tests_properties(app_footsteps PROPERTIES
      PASS_REGULAR_EXPRESSION "footsteps: own [1-9][0-9]*, others [1-9][0-9]*, landings [1-9][0-9]*; gunfire: shots [1-9][0-9]* \\(tails [1-9][0-9]*, shells [1-9][0-9]*\\), impacts [1-9][0-9]*, whiz [0-9]+; music track 0")
    add_test(NAME app_music_zoo COMMAND build_next --headless --seconds 1 --testmap zoo --content "${BN_CONTENT_OUT}")
    set_tests_properties(app_music_zoo PROPERTIES
      PASS_REGULAR_EXPRESSION "map ZOO: music track 3.*content: music3.bnsounds: sounds [0-9]+, music tracks 4")
    add_test(NAME app_mod_strider COMMAND build_next --headless --seconds 1 --mod "${BN_MOD_OUT}")
    set_tests_properties(app_mod_strider PROPERTIES
      PASS_REGULAR_EXPRESSION "enemies: 22 total, trooper 7, drone 5, zombie 1, runner 1, sprinter 1, soldier 1, brute 1, crawler 2, strider 3"
      FAIL_REGULAR_EXPRESSION "cannot|ERROR|\\[lua\\]")
    # M10.2: 4 игрока в одном процессе (боты), сеть-имитатор с задержкой и потерями, свой узел — клиент:
    # без рассинхронизации; нарочная порча состояния — рассинхронизация на ближайшей сверке и дампы.
    add_test(NAME app_net_local COMMAND build_next --headless --seconds 12 --net-local 4 --net-view 2
             --net-lat 40 --net-jitter 20 --net-loss 50)
    set_tests_properties(app_net_local PROPERTIES
      PASS_REGULAR_EXPRESSION "host checks ok [1-9][0-9]*, desync none"
      FAIL_REGULAR_EXPRESSION "desync YES|cannot|ERROR")
    # M10.3: три процесса (хост и два клиента) на этом компьютере по UDP — игра без рассинхронизации
    add_test(NAME app_net_udp COMMAND ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:build_next> -DPORT=27661
             -DDIR=${CMAKE_BINARY_DIR} "-DEMU=${CMAKE_CROSSCOMPILING_EMULATOR}"
             -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/BnNetUdpTest.cmake)
    set_tests_properties(app_net_udp PROPERTIES TIMEOUT 120)
    # M11.1: сохранение после тика 200 и загрузка — демо доигрывается до того же состояния
    add_test(NAME app_save_load COMMAND ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:build_next> -DDIR=${CMAKE_BINARY_DIR}
             "-DEMU=${CMAKE_CROSSCOMPILING_EMULATOR}" -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/BnSaveTest.cmake)
    set_tests_properties(app_save_load PROPERTIES TIMEOUT 120)
    # ADR-0016 (шаг 1 — позже): --tunnel и --net-password есть, но честно отвечают «пока нет»; игра по сети идёт как раньше
    add_test(NAME app_tunnel_stub COMMAND build_next --headless --seconds 1 --host 2 --port 27664 --tunnel --net-password x)
    set_tests_properties(app_tunnel_stub PROPERTIES
      PASS_REGULAR_EXPRESSION "--net-password: not available yet.*--tunnel: not available yet.*hosting a game for 2 players")
    # M11.2: settings.cfg — умолчания пишутся, правки руками читаются (с предупреждениями) и не затираются
    add_test(NAME app_settings COMMAND ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:build_next> -DDIR=${CMAKE_BINARY_DIR}
             "-DEMU=${CMAKE_CROSSCOMPILING_EMULATOR}" -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/BnSettingsTest.cmake)
    set_tests_properties(app_settings PROPERTIES TIMEOUT 60)
    add_test(NAME app_net_desync COMMAND build_next --headless --seconds 10 --net-local 3 --net-corrupt 300)
    set_tests_properties(app_net_desync PROPERTIES PASS_REGULAR_EXPRESSION "desync YES at tick 300.*desync dump|desync dump.*desync YES at tick 300")
    # Приёмка M7: «срез» собирается в редакторе приложения по журналу действий (edmacro) —
    # та же карта, что в test_edui (BN_EDMACRO_WORLD_FNV).
    add_test(NAME app_edit_slice COMMAND build_next --headless --seconds 1 --edit --new-map
             --edit-macro "${CMAKE_BINARY_DIR}/slice.journal" --save "${CMAKE_BINARY_DIR}/edit_slice.bnmap")
    set_tests_properties(app_edit_slice PROPERTIES
      PASS_REGULAR_EXPRESSION "editor: macro done, 25 sectors, 158 walls, 73 sprites, check 0, world hash 0x1ab5614b1cd7180b"
      FAIL_REGULAR_EXPRESSION "cannot|refusal\\(s\\) [1-9]|NOT DONE")
    # M14 (ADR-0022): «Мастерская» в приложении — журнал проходит два шага урока 2 (клавиши обучения — из журнала),
    # открывает и закрывает список уроков, F3 — показ шага 3 играется и откатывается.
    # DEVLOG #052: главное меню — все режимы Games по очереди в одной программе (сессии: всё освобождается,
    # следующая начинается с чистого листа; ASan/LSan — без утечек и висячих указателей)
    add_test(NAME app_sessions COMMAND build_next --headless
             --switch-test strider,slice,portals,voxels,build,net,tutor,editor,title,strider)
    set_tests_properties(app_sessions PROPERTIES
      PASS_REGULAR_EXPRESSION "session 1: title.*session 2: strider.*strider 3.*session 11: strider.*switch-test: done"
      FAIL_REGULAR_EXPRESSION "could not start|no mode|AddressSanitizer|LeakSanitizer|runtime error")
    # DEVLOG #054: мод и журнал рядом с программой — из папки с русскими буквами (Windows: путь UTF-8 → _wfopen)
    add_test(NAME app_utf8_path COMMAND ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:build_next> -DDIR=${CMAKE_BINARY_DIR}
             "-DEMU=${CMAKE_CROSSCOMPILING_EMULATOR}" -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/BnUtf8PathTest.cmake)
    set_tests_properties(app_utf8_path PROPERTIES TIMEOUT 120)
    add_test(NAME app_tutorial COMMAND build_next --headless --seconds 2 --lesson 2
             --edit-macro "${CMAKE_CURRENT_SOURCE_DIR}/tests/app/tutorial-lesson2.journal" --macro-speed 1)
    set_tests_properties(app_tutorial PROPERTIES
      PASS_REGULAR_EXPRESSION "lesson 2 step 2 done.*show lesson 2 step 3.*show done, the map is back \\(1 undo steps\\).*tutorial: screen 1, lesson 2, step 3, done mask 0x0"
      FAIL_REGULAR_EXPRESSION "cannot|NOT DONE")
  endif()
endif()
