# Build-Next

Собственный ретро-движок класса Build (2.5D-секторы и порталы, палитровая эстетика
1996–2004) на C11 для native и WebAssembly. Цель — оригинальная ретро-игра.

**Начните с [`HANDBOOK.md`](HANDBOOK.md)**, это главная точка входа. История и решения —
в [`DEVLOG.md`](DEVLOG.md).

| Документ | Что внутри |
|---|---|
| [HANDBOOK.md](HANDBOOK.md) | Что где лежит, статус, инварианты, как безопасно менять |
| [DEVLOG.md](DEVLOG.md) | Дневник разработки |
| [docs/spec/build-next-spec-v2.html](docs/spec/build-next-spec-v2.html) | Действующая спецификация (открыть в браузере) |
| [docs/research/BUILD-REFERENCE.md](docs/research/BUILD-REFERENCE.md) | Как устроены Build и Duke3D, проверено по коду |
| [docs/research/SOURCES.md](docs/research/SOURCES.md) | Библиография |
| [docs/research/ERRATA-v1.md](docs/research/ERRATA-v1.md) | Исправления к спецификации v1 |
| [docs/adr/](docs/adr/README.md) | Архитектурные решения |
| [docs/formats/BNMAP.md](docs/formats/BNMAP.md) | Формат карт BNMAP (и совместимость с MAP v7) |

Статус: **вехи M0–M4 завершены**: сборка native и WebAssembly, детерминированное ядро, симуляция 60 Гц,
программный 8-битный кадр с палитрой в шейдере (OpenGL 3.3 / WebGL2); мир из секторов и порталов,
формат карт BNMAP, импорт карт Build MAP v7, валидатор; 3D-рендер SW8 (стены, полы, порталы, наклоны,
небо, своя палитра, спрайты, решётки и стекло, зеркала, камера в тайл, HUD) — кадр побайтно одинаков
в native и в браузере; **физика и игрок** (движение со скольжением, ступеньки, прыжок, приседание,
вода, джетпак, лучи, видимость) — 10 минут записанного ввода повторяются с одинаковым хэшем на каждом
тике в native и в браузере. Следующая веха — M5 «Интерактивность и вертикальный срез».

Быстрый старт (подробно — HANDBOOK §8):

```bash
scripts/build_all.sh
```

Build Engine — © Ken Silverman. Duke Nukem 3D — © 3D Realms / Gearbox. Проект с ними не
связан, их код и ассеты не использует (см. ADR-0001).
