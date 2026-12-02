# THIRD-PARTY — сторонние компоненты Build-Next

Код, карты, тайлы, звуки, модели и иконки Build-Next — свои, под лицензией **0BSD** (файл `LICENSE`,
ADR-0017: без условий), правила «чистой комнаты» — ADR-0001. В программы и страницу игры входят и чужие компоненты. Ниже —
какие, куда входят, под какой лицензией и что она требует. Полные тексты уведомлений — в конце файла.

Этот файл лежит рядом с программой в каждом пакете и рядом со страницей веб-сборки. Его полноту
проверяет CTest `clean_room` (каталоги `third_party/`); при добавлении зависимости обновите таблицу
и HANDBOOK §10.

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
