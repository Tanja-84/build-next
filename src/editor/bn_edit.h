/*
 * bn_edit.h — ядро редактора карт (M7, spec v2 §7 M7): операции над миром, которые сохраняют
 * инварианты (HANDBOOK §6), и отмена/повтор.
 *
 * Операции (как в редакторе Build: рисование секторов, разбиение, соединение, перетаскивание
 * точек — поведение и код свои, ADR-0001):
 *   - нарисовать сектор: в пустоте (новая комната; общие рёбра с соседями становятся порталами)
 *     или целиком внутри сектора (внутренний сектор: у внешнего появляется остров-портал);
 *   - разбить сектор линией от вершины к вершине его контура; соединить два соседних;
 *   - удалить сектор; передвинуть, вставить, удалить точку (у обеих сторон портала сразу);
 *   - спрайты; поля секторов, стен, спрайтов и старта.
 * Геометрические операции идут через «модель»: мир раскладывается на секторы и контуры,
 * правится и собирается заново — индексы стен, point2 и порталы пересчитываются, свойства
 * стен едут вместе со своими рёбрами. После операции — валидатор и проверка пересечений
 * стен; если стало хуже, мир возвращается как был, а причина — в bn_edit_error.
 *
 * Отмена — снимки BNMAP до каждой операции (или группы операций), до 256 шагов и 64 МБ.
 * Код целочисленный (проверяется sim_purity): одни и те же действия дают одну и ту же карту
 * на native и wasm.
 */
#ifndef BN_EDIT_H
#define BN_EDIT_H

#include <stddef.h>
#include <stdint.h>
#include "world/bn_world.h"
#include "world/bn_map_builder.h"

typedef struct bn_edit bn_edit;

/* Новый сектор в пустоте — эти высоты (как у тестовых карт). */
#define BN_EDIT_DEFAULT_CEILZ (-16384)
#define BN_EDIT_DEFAULT_FLOORZ 0

bn_edit    *bn_edit_create(bn_world *w);          /* редактирует w на месте */
void        bn_edit_destroy(bn_edit *ed);
bn_world   *bn_edit_world(bn_edit *ed);
const char *bn_edit_error(const bn_edit *ed);
uint32_t    bn_edit_revision(const bn_edit *ed);  /* растёт при каждом изменении */

/* ---- отмена ---- */
int     bn_edit_undo(bn_edit *ed);                /* 0 — отменено, −1 — нечего */
int     bn_edit_redo(bn_edit *ed);
int32_t bn_edit_undo_count(const bn_edit *ed);
int32_t bn_edit_redo_count(const bn_edit *ed);
/* Группа: несколько операций — один шаг отмены (вложенность допускается). */
void    bn_edit_group_begin(bn_edit *ed);
void    bn_edit_group_end(bn_edit *ed);
/* Начать с чистого листа (новая карта или загрузка): история отмены очищается. */
void    bn_edit_reset_history(bn_edit *ed);
void    bn_edit_clear_redo(bn_edit *ed);            /* M14: забыть повтор (после показа в обучении) */

/* ---- геометрия (0 — успех; −1 — отказ, мир не изменён) ---- */
int bn_edit_add_sector(bn_edit *ed, const bn_point *pts, int32_t n, int32_t *out_sector);
/* path[0] и path[n−1] — вершины одного контура сектора, остальные — внутри него. */
int bn_edit_split_sector(bn_edit *ed, int32_t sector, const bn_point *path, int32_t n);
int bn_edit_join_sectors(bn_edit *ed, int32_t a, int32_t b);   /* результат — сектор a (индекс может сдвинуться) */
int bn_edit_delete_sector(bn_edit *ed, int32_t sector);
int bn_edit_move_point(bn_edit *ed, bn_coord x, bn_coord y, bn_coord nx, bn_coord ny);
int bn_edit_insert_point(bn_edit *ed, int32_t wall, bn_coord x, bn_coord y);
int bn_edit_delete_point(bn_edit *ed, bn_coord x, bn_coord y);
/* M12.4 (ADR-0020): перенос стены (оба конца; порталы на ней тянут парные края) и сектора целиком (вершины,
 * спрайты; общие вершины с соседями едут — соседи растягиваются; преобразования его порталов
 * пересчитываются — дальний конец остаётся на месте). Вставка копии сектора: контур pts, вид сектора look
 * (на включённом этаже — с полом этажа) и стен walls[i] (ребро pts[i] → pts[i+1]); одна операция отмены. */
int bn_edit_move_wall(bn_edit *ed, int32_t wall, bn_coord dx, bn_coord dy);
int bn_edit_move_sector(bn_edit *ed, int32_t sector, bn_coord dx, bn_coord dy);
int bn_edit_paste_sector(bn_edit *ed, const bn_point *pts, int32_t n, const bn_sector *look, const bn_wall *walls, int32_t *out_sector);

/* ---- M12.3 (ADR-0020): порталы ADR-0009 ----
 * Стена ↔ стена: обе глухие (без проёма и портала), одной длины; поворот на 90°·k и перенос находятся
 * сами (ребро A после преобразования — обратное ребро B), dz — разница полов; судья — валидатор (высоты
 * у стыка). Пол верхнего ↔ потолок нижнего: контуры совпадают после поворота и переноса, плоскости ровные.
 * flags — BN_PORTAL_BLOCK (окно), BN_PORTAL_WATER (вода). Разрыв — обе записи пары.
 * Этаж выше / ниже — новый сектор того же внешнего контура над (под) сектором, той же высоты и вида,
 * связанный порталом плоскости (проём между этажами); одна операция отмены.
 * bn_edit_move_point переносит и вершины по ту сторону порталов: парную вершину стены-портала и
 * вершину связанного контура TROR (через преобразование портала) — портал едет с геометрией. */
int bn_edit_link_walls(bn_edit *ed, int32_t a, int32_t b, uint16_t flags);
int bn_edit_link_planes(bn_edit *ed, int32_t upper, int32_t lower, uint16_t flags);
int bn_edit_unlink_wall(bn_edit *ed, int32_t wall);
int bn_edit_unlink_plane(bn_edit *ed, int32_t sector, int floor);
int bn_edit_extend_sector(bn_edit *ed, int32_t sector, int up, int32_t *out_sector);

/* ---- M13 (ADR-0021): наклоны, ступени, межэтажные пандусы ----
 * Наклон — heinum относительно первой стены сектора (ось наклона), как в Build; формат не меняется.
 * set_hinge: стена внешнего контура становится осью (первой стеной: контур поворачивается, индексы стен сектора
 *   сдвигаются); пол и потолок пересчитываются так, чтобы поверхность не сдвинулась (точно — при параллельной
 *   оси, иначе та же высота у новой оси и проекция уклона на её нормаль).
 * set_slope: уклон плоскости (0 — ровно), высота у оси не меняется.
 * ramp: плоскость проходит через ось на высоте соседа за ней и через середину самой дальней от оси стены на
 *   высоте соседа за той стеной. Сосед за стеной — сектор за совпадающей встречной стеной (связанной или нет),
 *   перекрывающийся по высоте; у оси — с самым нижним полом, у дальней стены — с самым верхним (для потолка —
 *   потолки тех же секторов). Ось — нижний конец пандуса.
 * stairs: сектор из 4 стен делится поперёк на N полос от оси до противоположной стены; пол полосы k —
 *   z0 + (z1 − z0)·(k+1)/N (z0, z1 — как у пандуса), N — наименьшее (≥ 2), при котором ступень не выше riser.
 *   Встречные стены боков режутся теми же точками. Одна операция отмены.
 * merge_up: сквозной сектор в два этажа (межэтажный пандус и лестница): ближайший сектор выше — с тем же
 *   контуром (уходит, его потолок — наш) или с нашим контуром строго внутри (в его полу появляется проём —
 *   остров по нашему контуру; его потолок — наш).
 * После ramp, set_slope, stairs и merge_up проёмы (nextwall) стен сектора выбираются заново по высоте: из
 * совпадающих встречных стен — сосед с перекрывающимся промежутком и ближайшим полом. */
int bn_edit_set_hinge(bn_edit *ed, int32_t wall);
int bn_edit_set_slope(bn_edit *ed, int32_t sector, int floor, int32_t heinum);
int bn_edit_ramp(bn_edit *ed, int32_t sector, int floor);
int bn_edit_stairs(bn_edit *ed, int32_t sector, int32_t riser, int32_t *out_steps);
int bn_edit_merge_up(bn_edit *ed, int32_t sector);

/* ---- спрайты ---- */
int bn_edit_add_sprite(bn_edit *ed, bn_coord x, bn_coord y, int32_t picnum, int32_t *out_sprite);
int bn_edit_delete_sprite(bn_edit *ed, int32_t sprite);
int bn_edit_move_sprite(bn_edit *ed, int32_t sprite, bn_coord x, bn_coord y, bn_coord z);

/* ---- поля ---- */
enum { BN_EK_SECTOR = 0, BN_EK_WALL, BN_EK_SPRITE, BN_EK_START, BN_EK_COUNT };
enum {   /* поля сектора */
    BN_EF_S_CEILZ = 0, BN_EF_S_FLOORZ, BN_EF_S_CEILPIC, BN_EF_S_FLOORPIC, BN_EF_S_CEILSHADE, BN_EF_S_FLOORSHADE,
    BN_EF_S_CEILPAL, BN_EF_S_FLOORPAL, BN_EF_S_CEILSTAT, BN_EF_S_FLOORSTAT, BN_EF_S_CEILHEI, BN_EF_S_FLOORHEI,
    BN_EF_S_CEILXPAN, BN_EF_S_CEILYPAN, BN_EF_S_FLOORXPAN, BN_EF_S_FLOORYPAN, BN_EF_S_VISIBILITY,
    BN_EF_S_LOTAG, BN_EF_S_HITAG, BN_EF_S_EXTRA, BN_EF_S_COUNT
};
enum {   /* поля стены */
    BN_EF_W_PICNUM = 0, BN_EF_W_OVERPIC, BN_EF_W_SHADE, BN_EF_W_PAL, BN_EF_W_XREPEAT, BN_EF_W_YREPEAT,
    BN_EF_W_XPAN, BN_EF_W_YPAN, BN_EF_W_CSTAT, BN_EF_W_LOTAG, BN_EF_W_HITAG, BN_EF_W_EXTRA, BN_EF_W_COUNT
};
enum {   /* поля спрайта */
    BN_EF_P_X = 0, BN_EF_P_Y, BN_EF_P_Z, BN_EF_P_PICNUM, BN_EF_P_CSTAT, BN_EF_P_SHADE, BN_EF_P_PAL,
    BN_EF_P_XREPEAT, BN_EF_P_YREPEAT, BN_EF_P_CLIPDIST, BN_EF_P_XOFFSET, BN_EF_P_YOFFSET, BN_EF_P_ANG,
    BN_EF_P_STATNUM, BN_EF_P_LOTAG, BN_EF_P_HITAG, BN_EF_P_EXTRA, BN_EF_P_XVEL, BN_EF_P_YVEL, BN_EF_P_ZVEL,
    BN_EF_P_COUNT
};
enum { BN_EF_T_X = 0, BN_EF_T_Y, BN_EF_T_Z, BN_EF_T_ANG, BN_EF_T_COUNT };   /* старт игрока */

int32_t     bn_edit_field_count(int kind);
const char *bn_edit_field_name(int kind, int field);          /* латиница, для панели свойств */
/* Значение поля; углы — в единицах Build 0..2047. 0 — успех. */
int         bn_edit_get(const bn_world *w, int kind, int32_t index, int field, int32_t *value);
int         bn_edit_set(bn_edit *ed, int kind, int32_t index, int field, int32_t value);
/* Старт игрока целиком (точка должна быть внутри сектора; угол — Build 0..2047). */
int         bn_edit_set_start(bn_edit *ed, bn_coord x, bn_coord y, bn_coord z, int32_t ang);

/* ---- запросы ---- */
/* Стены, начинающиеся в точке (x, y), — до max индексов; возвращает их число. */
int32_t bn_edit_walls_at(const bn_world *w, bn_coord x, bn_coord y, int32_t *out, int32_t max);
/* Сектор, внутри которого точка (−1 — нигде). */
int32_t bn_edit_sector_at(const bn_world *w, bn_coord x, bn_coord y);
/* Проверка, как перед сохранением: число ошибок валидатора и пересечений стен (пересечения — только у
 * секторов, перекрывающихся по высоте: этажи друг над другом — не пересечение, ADR-0020). */
int32_t bn_edit_check(const bn_world *w, char *msg, size_t msglen);

/* ---- M12 (ADR-0020): этажи по высоте ----
 * Промежуток сектора — от высшей точки потолка до низшей точки пола. Этаж с полом z — полоса высоты
 * BN_EDIT_LEVEL_H над z; сектор на этаже, если его промежуток заходит в полосу. Секторы друг над другом
 * не мешают друг другу: проверки пересечений и сцепление стен — только у перекрывающихся по высоте.
 * bn_edit_set_level(ed, 1, z) включает этаж для операций: новый сектор в пустоте — пол z, высота по
 * умолчанию; «внутри какого сектора контур» и пересечения нового контура — только секторы этажа. */
#define BN_EDIT_LEVEL_H 16384
void     bn_edit_set_level(bn_edit *ed, int on, bn_coord z);
int      bn_edit_level(const bn_edit *ed, bn_coord *z);            /* 1 — этаж включён */
void     bn_edit_sector_zrange(const bn_world *w, int32_t s, bn_coord *top, bn_coord *bot);
int      bn_edit_on_level(const bn_world *w, int32_t s, bn_coord z);
/* Сектор под точкой на этаже z (on == 0 — любой, как bn_edit_sector_at). Из нескольких — тот, чей
 * промежуток содержит высоту чуть выше пола этажа. */
int32_t  bn_edit_sector_at_level(const bn_world *w, bn_coord x, bn_coord y, int on, bn_coord z);

#endif /* BN_EDIT_H */
