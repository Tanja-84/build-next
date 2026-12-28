# THIRD-PARTY — сторонние компоненты Build-Next

Код, карты, процедурные тайлы, синтезированные звуки, модели и иконки Build-Next — свои, под лицензией **0BSD**
(файл `LICENSE`, ADR-0017: без условий), правила «чистой комнаты» — ADR-0001. В программы и страницу игры входят и
чужие компоненты. Ниже — какие, куда входят, под какой лицензией и что она требует. Полные тексты уведомлений — в
конце файла. Чужие **ассеты** базового контента (картинки, звуки, музыка; только CC0) — в разделе «Ассеты».

Этот файл лежит рядом с программой в каждом пакете и рядом со страницей веб-сборки. Его полноту
проверяет CTest `clean_room` (каталоги `third_party/`); при добавлении зависимости обновите таблицу
и HANDBOOK §10.

Папка `ihor/` — отдельная игра для Mega Drive, в сборки Build-Next она не входит. Её сторонние компоненты перечислены в
`ihor/README.md`, раздел «Чужое».

## Что куда входит

| Компонент | Версия | Лицензия (SPDX) | Web | Windows 7 (MinGW) | Windows 10 (MSVC) | Что требует при распространении |
|---|---|---|:-:|:-:|:-:|---|
| SDL3 | 3.4.20 | Zlib | ✓ | ✓ | ✓ | в программе — ничего; изменённые исходники помечать как изменённые |
| — yuv2rgb (внутри SDL3) | — | BSD-3-Clause | ✓ | ✓ | ✓ | **уведомление в документации** (ниже) |
| — fdlibm (libm внутри SDL3) | — | Sun (разрешительная) | ✓ | ✓ | ✓ | сохранить уведомление (ниже) |
| — HIDAPI (внутри SDL3) | — | исходная лицензия HIDAPI (выбрана из трёх: GPL-3.0, BSD-3-Clause, исходная) | — | ✓ | ✓ | сохранить копирайт в исходниках (ниже) |
| — stb_image (внутри SDL3) | — | MIT или Unlicense (на выбор) | ✓ | ✓ | ✓ | выбрана MIT — уведомление ниже |
| — miniz (внутри SDL3) | — | Unlicense | ✓ | ✓ | ✓ | ничего |
| — dlmalloc (внутри SDL3) | — | CC0-1.0 | ✓ | ✓ | ✓ | ничего |
| Lua (`third_party/lua-5.4.7`) | 5.4.7 | MIT | ✓ | ✓ | ✓ | **уведомление** (ниже) |
| Среда выполнения Emscripten (`build_next.js`, часть `build_next.wasm`) | 7.0.1 | MIT (или NCSA) | ✓ | — | — | **уведомление** (ниже) |
| — musl libc (в составе Emscripten) | — | MIT | ✓ | — | — | **уведомление** (ниже) |
| — compiler-rt (LLVM, в составе Emscripten) | — | Apache-2.0 WITH LLVM-exception | ✓ | — | — | для собранной программы — ничего (исключение LLVM) |
| Среда выполнения MinGW-w64 (CRT, mingwex, gdtoa) | 11.0.1 (Ubuntu 24.04) | ZPL-2.1 и другие разрешительные | — | ✓ | — | **уведомления** — файл `licenses/mingw-w64-runtime.txt` в пакете |
| libgcc (статически) | GCC 13 | GPL-3.0-or-later WITH GCC-exception-3.1 | — | ✓ | — | ничего (исключение GCC Runtime Library) |
| Среда выполнения Microsoft C (статически, `/MT`) | Visual Studio 2022 | лицензия Visual Studio (распространяемый код) | — | — | ✓ | ничего |
| cloudflared — **позже**, ADR-0016 шаг 1 | — | Apache-2.0 | — | (✓) | (✓) | LICENSE и NOTICE рядом с `cloudflared.exe` |

Не входят в программы (только сборка и проверка): CMake, Ninja, компилятор Emscripten, Node.js,
Playwright, Mesa и SwiftShader (CI), Wine (CI).

Native-сборки для Linux и macOS собираются из исходников; системные библиотеки (X11, Wayland,
ALSA, PulseAudio, OpenGL) SDL3 подгружает с машины пользователя, с программой они не
распространяются.

## Ассеты (базовый контент игры, ADR-0018)

Тайлы, звуки и музыка базового контента (`content/base.bntiles`, `content/base.bnsounds`, `content/musicN.bnsounds`; исходники —
`game/content/`) сделаны из чужих свободных ассетов склада `assets/library/`. Все — **CC0 1.0** (отказ от прав:
https://creativecommons.org/publicdomain/zero/1.0/): их можно менять и распространять с любой целью, указывать автора
не обязательно. Мы указываем: так видно, откуда взят каждый файл, и так просили многие авторы. Изменения: вырезка из
листов, фон → прозрачный, масштаб, перевод в палитру Build-Next (256 цветов); звуки — моно 22050 Гц, обрезка, громкость,
IMA ADPCM. Какой тайл и звук из какого файла — `game/content/README.md`.

| Что в игре | Пак | Автор | Источник |
|---|---|---|---|
| стены, двери, табличка EXIT, вода, конвейер, телепорт, ковёр | LAB textures | mutantleg | https://opengameart.org/content/lab-textures |
| решётка, рубильники, полосы опасности | Lab2 Alpha Textures | mutantleg | https://opengameart.org/content/lab2-alpha-textures |
| кирпич, плитка пола, завалы, плакат | Old school fps wall textures | knekko | https://opengameart.org/content/old-school-fps-wall-textures |
| небо | Retro Skyboxes Pack | vladislavzh | https://opengameart.org/content/retro-skyboxes-pack |
| бочка | Dark Military Fantasy Textures | CptDrunkBear | https://opengameart.org/content/dark-military-fantasy-textures |
| оружие в руках, фонарь, снаряды, обломки, гранаты, ракетница, ящик, ключ-карты | LAB sprites | mutantleg | https://opengameart.org/content/lab-sprites |
| «пехотинец» (охранник) | Human guard for sprite-based FPS | nmn | https://opengameart.org/content/human-guard-for-sprite-based-fps |
| «дрон» (летающий дроид), «часовой» (офицер) | листы со страницы Harkubus | nmn | https://opengameart.org/content/monster-for-3d-fps-based-on-sprites-harkubus |
| аптечки, броня, патроны, ракеты | Items: armor, health, ammo | nmn | https://opengameart.org/content/items-armor-health-ammo |
| дерево | Decorations: torches, trees, some corpses | nmn | https://opengameart.org/content/decorations-torches-trees-some-corpses |
| взрыв, искры | Explosion Animation | den_yes | https://opengameart.org/content/explosion-animation-1 |
| прицел | 64 crosshairs pack | para | https://opengameart.org/content/64-crosshairs-pack |
| ракета, телепорт, взрывы, гул машин, сигнал дроида | 50 CC0 Sci-Fi SFX | rubberduck | https://opengameart.org/content/50-cc0-sci-fi-sfx |
| взрыв гранаты | 25 CC0 bang / firework SFX | rubberduck | https://opengameart.org/content/25-cc0-bang-firework-sfx |
| выключатель, всплеск, стекло | 100 CC0 SFX | rubberduck | https://opengameart.org/content/100-cc0-sfx |
| бросок, фоновый гул, шаги по дереву и воде | 100 CC0 SFX #2 | rubberduck | https://opengameart.org/content/100-cc0-sfx-2 |
| отскок, ключи | 100 CC0 metal and wood SFX | rubberduck | https://opengameart.org/content/100-cc0-metal-and-wood-sfx |
| двери, землетрясение, поезд, лампа, лазер дрона | Sci-Fi Sounds | Kenney | https://opengameart.org/content/sci-fi-sounds |
| «заперто», стартер лампы | Interface Sounds | Kenney | https://opengameart.org/content/interface-sounds |
| секрет, попадание плазмы | 63 Digital sound effects | Kenney | https://opengameart.org/content/63-digital-sound-effects-lasers-phasers-space-etc |
| подбор | Residue-sfx | facadegaikan | https://opengameart.org/content/residue-sfx |
| подбор оружия | Gun reload sounds | SpringySpringo | https://opengameart.org/content/gun-reload-sounds |
| крики и боль | Male Grunt/Yelling sounds | haeldb | https://opengameart.org/content/male-gruntyelling-sounds |
| смерть | Death sounds | Exewin | https://opengameart.org/content/death-sounds-0 |
| уровень пройден | Dark Sci-Fi Audio Pack (victory) | srg774 | https://opengameart.org/content/dark-sci-fi-audio-pack |
| шаги по камню | Fantozzi's Footsteps (Grass/Sand & Stone) | Fantozzi, qubodup | https://opengameart.org/content/fantozzis-footsteps-grasssand-stone |
| шаги по металлу | Metal footsteps on concrete | thimras | https://opengameart.org/content/metal-footsteps-on-concrete |
| приземление | Platformer Sounds: Terminal, Interaction, Door, Shots, Bang and Footsteps | yd | https://opengameart.org/content/platformer-sounds-terminal-interaction-door-shots-bang-and-footsteps |
| музыка «среза» и карт модов | Night Prowler | Section 31 - Tech | https://opengameart.org/content/night-prowler |
| музыка меню | Loading screen loop | haeldb | https://opengameart.org/content/loading-screen-loop |
| музыка порталов и прочих тестовых карт | Dark Sci-Fi Audio Pack (transmission, airy) | srg774 | https://opengameart.org/content/dark-sci-fi-audio-pack |
| музыка «Зоопарка» | rocky musicloop | johndekale | https://opengameart.org/content/rocky-musicloop |
| музыка ловушек | Psycho Punch / Loop / FPS / Shoot 'em up | Kilua Boy | https://opengameart.org/content/psycho-punch-loop-fps-shoot-em-up |

Звуки оружия (выстрелы пистолета и винтовки, эхо, гильзы, попадания, рикошеты, свист пули, сухой щелчок; DEVLOG #050) —
не сторонние: это собственные звуки автора Build-Next из его проекта Saltline / Trinity Arena
(`assets/library/sounds/author-saltline-weapons/SOURCE.txt`).

**Пак ROOFRUN Arena** (DEVLOG #056–#059, ADR-0023) — кадры пистолета и шести стволов в руках, гранаты, ноги пинка, рук
толчка, героя (тело игрока), пяти видов зомби, предметы, эффекты попаданий и взрыва и 80 звуков
(`game/content/art/roofrun`, `game/content/sounds/roofrun`; пакеты `roofrun.bntiles`, `roofrun.bnsounds`). Пак
передан автору Build-Next в подарок; сделан с помощью нейросетей (Tripo, ARDY, Stable Audio) и собственных моделей и
анимаций; автор Build-Next разрешил брать из него всё (2026-12-16). Что взято и что отмечают документы самого пака
(клипы рук — переработка купленного пака FPSMC; клипы видеозахвата `vid_*` — только некоммерческие, в игре не
используются) — `assets/library/author-roofrun/SOURCE.txt`.

## Тексты уведомлений

### SDL3 — Zlib

```text
Copyright (C) 1997-2026 Sam Lantinga <slouken@libsdl.org>
  
This software is provided 'as-is', without any express or implied
warranty.  In no event will the authors be held liable for any damages
arising from the use of this software.

Permission is granted to anyone to use this software for any purpose,
including commercial applications, and to alter it and redistribute it
freely, subject to the following restrictions:
  
1. The origin of this software must not be misrepresented; you must not
   claim that you wrote the original software. If you use this software
   in a product, an acknowledgment in the product documentation would be
   appreciated but is not required. 
2. Altered source versions must be plainly marked as such, and must not be
   misrepresented as being the original software.
3. This notice may not be removed or altered from any source distribution.
```

### yuv2rgb (в составе SDL3) — BSD-3-Clause

```text
Copyright (c) 2016, Adrien Descamps
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:

* Redistributions of source code must retain the above copyright notice, this
  list of conditions and the following disclaimer.

* Redistributions in binary form must reproduce the above copyright notice,
  this list of conditions and the following disclaimer in the documentation
  and/or other materials provided with the distribution.

* Neither the name of yuv2rgb nor the names of its
  contributors may be used to endorse or promote products derived from
  this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```

### HIDAPI (в составе SDL3, только native) — исходная лицензия HIDAPI (выбрана из трёх)

```text
 HIDAPI - Multi-Platform library for
 communication with HID devices.

 Copyright 2009, Alan Ott, Signal 11 Software.
 All Rights Reserved.
 
 This software may be used by anyone for any reason so
 long as the copyright notice in the source files
 remains intact.
```

### libm (в составе SDL3: fdlibm Sun Microsystems)

```text
Copyright (C) 1993 by Sun Microsystems, Inc. All rights reserved.

Developed at SunPro, a Sun Microsystems, Inc. business.
Permission to use, copy, modify, and distribute this
software is freely granted, provided that this notice
is preserved.
```

### stb_image (в составе SDL3) — MIT (или Public Domain, на выбор)

```text
ALTERNATIVE A - MIT License
Copyright (c) 2017 Sean Barrett
Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies
of the Software, and to permit persons to whom the Software is furnished to do
so, subject to the following conditions:
The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.
THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

### Lua 5.4.7 — MIT

```text
Copyright (C) 1994-2024 Lua.org, PUC-Rio.

Permission is hereby granted, free of charge, to any person obtaining
a copy of this software and associated documentation files (the
"Software"), to deal in the Software without restriction, including
without limitation the rights to use, copy, modify, merge, publish,
distribute, sublicense, and/or sell copies of the Software, and to
permit persons to whom the Software is furnished to do so, subject to
the following conditions:

The above copyright notice and this permission notice shall be
included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
```

### Emscripten (среда выполнения web-сборки: build_next.js и часть wasm) — MIT

```text
Copyright (c) 2010-2014 Emscripten authors, see AUTHORS file.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
```

### musl libc (в составе Emscripten, web-сборка) — MIT

```text
Copyright © 2005-2020 Rich Felker, et al.

Permission is hereby granted, free of charge, to any person obtaining
a copy of this software and associated documentation files (the
"Software"), to deal in the Software without restriction, including
without limitation the rights to use, copy, modify, merge, publish,
distribute, sublicense, and/or sell copies of the Software, and to
permit persons to whom the Software is furnished to do so, subject to
the following conditions:

The above copyright notice and this permission notice shall be
included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND,
EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT,
TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
```

### MinGW-w64 runtime (только пакет для Windows 7)

Уведомления среды выполнения MinGW-w64 (ZPL-2.1; gdtoa — Lucent Technologies и David M. Gay;
другие файлы — общественное достояние и разрешительные лицензии) кладутся в пакет при сборке:
`packaging/windows/package.sh` копирует файл `copyright` пакета Ubuntu `mingw-w64-common` в
`licenses/mingw-w64-runtime.txt`.

### compiler-rt (LLVM)

Apache License 2.0 with LLVM Exceptions. По исключению LLVM распространение собранной программы,
в которую вошли части compiler-rt, не требует уведомления. Текст: https://llvm.org/LICENSE.txt.
