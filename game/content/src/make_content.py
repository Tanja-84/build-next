#!/usr/bin/env python3
"""make_content.py — базовый контент игры из склада assets/library (ADR-0018).

Готовит исходники для штатных инструментов движка:
  game/content/art/*.tga      картинки тайлов (RGBA, TGA со сжатием RLE)
  game/content/base.tiles     манифест tilepack (номер тайла → картинка, флаги)
  game/content/sounds/*.wav   звуки: моно, 22050 Гц, 16 бит (как банк движка, bn_audio.h)
  game/content/music/*.wav    музыка: моно, 22050 Гц, 16 бит (пакет кодирует её в IMA ADPCM)
  game/content/base.sounds    манифест soundpack (номер звука → файл, громкость)

Сборка (CMake, цель game_content) делает из них content/base.bntiles и content/base.bnsounds.
Скрипт нужен только при смене ассетов: результат лежит в репозитории, сборке не нужны ни
Python, ни Pillow, ни ffmpeg. Запуск из корня репозитория:

    python3 game/content/src/make_content.py            # всё
    python3 game/content/src/make_content.py art        # только картинки
    python3 game/content/src/make_content.py sounds     # только звуки и музыка

Нужны Pillow, numpy и ffmpeg. Вывод детерминирован: те же исходники — те же файлы.
Откуда каждая картинка и звук — в таблицах ниже (ART, SOUNDS, MUSIC) и в game/content/README.md.
"""
import os
import subprocess
import sys

import numpy as np
from PIL import Image

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..', '..'))
LIB = os.path.join(ROOT, 'assets', 'library')
OUT = os.path.join(ROOT, 'game', 'content')

CYAN = (0, 255, 255)


# ---------------------------------------------------------------- картинки

_USED = []          # файлы склада, прочитанные с прошлой записи тайла (для SOURCES.tsv)


def load(rel):
    _USED.append(rel)
    return Image.open(os.path.join(LIB, rel)).convert('RGBA')


class Tiles(list):
    """Список тайлов (номер, имя, картинка, флаги, источники): источники — файлы склада, прочитанные
    с прошлой записи (если новых нет — те же, что у прошлой: кадры одного листа, разбитый фонарь)."""
    def append(self, t):
        src = sorted(set(_USED)) or (self[-1][4] if self else [])
        _USED.clear()
        super().append(tuple(t) + (src,))


def key_out(img, colors, tol=40):
    """Цвета фона (и близкие к ним) — прозрачные."""
    a = np.array(img)
    for c in colors:
        d = np.abs(a[:, :, :3].astype(int) - np.array(c)).sum(axis=2)
        a[d <= tol, 3] = 0
    return Image.fromarray(a, 'RGBA')


def harden(img):
    """Альфа — только 0 или 255 (движок различает «прозрачно» и «нет»)."""
    a = np.array(img)
    a[:, :, 3] = np.where(a[:, :, 3] >= 128, 255, 0)
    a[a[:, :, 3] == 0] = 0
    return Image.fromarray(a, 'RGBA')


def bbox(img):
    b = img.getchannel('A').point(lambda v: 255 if v >= 128 else 0).getbbox()
    return b if b else (0, 0, img.width, img.height)


def trim(img):
    return img.crop(bbox(img))


def scale(img, k):
    if k == 1:
        return img
    w, h = max(1, round(img.width * k)), max(1, round(img.height * k))
    if k >= 2 and k == int(k):
        return img.resize((w, h), Image.NEAREST)            # пиксель-арт: целое увеличение
    return harden(img.convert('RGBa').resize((w, h), Image.LANCZOS).convert('RGBA'))


def legs_x(img):
    """Опорная точка по X: середина непрозрачного в нижних 40 % (ноги), а не рамки кадра:
    так фигура не «прыгает» между кадрами, когда в кадре вытянута рука или оружие."""
    a = np.array(img)[:, :, 3] >= 128
    h = a.shape[0]
    ys, xs = np.nonzero(a[int(h * 0.6):, :])
    return float(np.median(xs)) if len(xs) else img.width / 2


def place(img, w, h, ax=None, bottom=0):
    """Положить на прозрачный холст w×h: низ — на bottom пикселей выше края, ax — в середину."""
    c = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    ax = img.width / 2 if ax is None else ax
    x = int(round(w / 2 - ax))
    y = h - bottom - img.height
    c.alpha_composite(img, (max(0, x), max(0, y)), (max(0, -x), max(0, -y)))
    return c


def from_sheet(rel, box, bg, mirror=False):
    x, y, w, h = box
    im = key_out(load(rel).crop((x - 2, y - 2, x + w + 2, y + h + 2)), bg)
    im = trim(im)
    return im.transpose(Image.FLIP_LEFT_RIGHT) if mirror else im


def frame(img, size, k=1, anchor='legs', bottom=0):
    img = scale(img, k)
    ax = legs_x(img) if anchor == 'legs' else None
    return place(img, size[0], size[1], ax, bottom)


def seamless_sky(rel, face_x, out_w, out_h, overlap=128):
    """Небо движка — цилиндр из 4 повторов тайла (sw8_render.c, draw_sky_column): один тайл —
    90°. Берём из панорамы (2048 px = 360°) кусок 512 + overlap и сводим края плавным
    переходом, чтобы повтор был без шва; по высоте — середина тайла на горизонте."""
    pano = load(rel)
    pw, ph = pano.size
    q = pw // 4
    strip = np.array(pano.crop((face_x, 0, face_x + q + overlap, ph)).convert('RGB')).astype(np.float64) \
        if face_x + q + overlap <= pw else None
    if strip is None:
        a = np.array(pano.convert('RGB')).astype(np.float64)
        a = np.concatenate([a, a], axis=1)
        strip = a[:, face_x:face_x + q + overlap]
    out = strip[:, :q].copy()
    for i in range(overlap):
        t = i / overlap                                   # 0 → берём из хвоста, 1 → из начала
        out[:, i] = strip[:, i] * t + strip[:, q + i] * (1 - t)
    img = Image.fromarray(np.clip(out + 0.5, 0, 255).astype(np.uint8), 'RGB').convert('RGBA')
    return img.resize((out_w, out_h), Image.LANCZOS)


def crosshair(rel, cell, n=16):
    """Прицел из листа 64×64-клеток: уменьшение «по максимуму альфы», чтобы тонкие линии
    не пропали; цвет — белый."""
    im = load(rel)
    cx, cy = cell
    c = np.array(im.crop((cx * 64, cy * 64, cx * 64 + 64, cy * 64 + 64))).astype(int)
    a = np.minimum(c[:, :, 3], c[:, :, :3].max(axis=2))      # линии — светлые на тёмном или по альфе
    k = 64 // n
    m = a.reshape(n, k, n, k).max(axis=(1, 3))
    out = np.zeros((n, n, 4), np.uint8)
    out[m >= 128] = (255, 255, 255, 255)
    return Image.fromarray(out, 'RGBA')


def glow_lamp(rel, emit_rel, halo=9, core=5, k=0.875):
    """Фонарь — источник света true color (ADR-0013): свет берётся из fullbright-пикселей, радиус растёт с их
    числом, высота — по их «центру тяжести». Как у процедурного фонаря: стекло фонаря (маска свечения пака) —
    белое, вокруг — тёплый ореол радиусом halo на прозрачном фоне; вместе ~200 светящихся пикселей."""
    im, em = load(rel), load(emit_rel)
    em = place(scale(em.convert('RGBa').convert('RGBA'), k), im.width, im.height)   # 56 px: ореолу хватает места сверху
    im = place(scale(im, k), im.width, im.height)
    a, e = np.array(im), np.array(em)
    lit = (e[:, :, :3].astype(int).sum(axis=2) > 120) & (a[:, :, 3] >= 128)
    ys, xs = np.nonzero(lit)
    cy, cx = ys.mean(), xs.mean()
    yy, xx = np.mgrid[0:a.shape[0], 0:a.shape[1]]
    d2 = (yy - cy) ** 2 + (xx - cx) ** 2
    ring = (d2 <= halo * halo) & (a[:, :, 3] < 128)
    a[ring] = (255, 190, 70, 255)
    a[(d2 <= core * core) & ring] = (255, 230, 120, 255)
    a[lit] = (255, 250, 200, 255)
    return Image.fromarray(a, 'RGBA'), lit


def dark_lamp(rel, emit_rel, k=0.875):
    """Разбитый фонарь: стекло тёмное, ореола нет."""
    im, em = load(rel), load(emit_rel)
    em = place(scale(em.convert('RGBa').convert('RGBA'), k), im.width, im.height)
    im = place(scale(im, k), im.width, im.height)
    a, e = np.array(im), np.array(em)
    lit = (e[:, :, :3].astype(int).sum(axis=2) > 120) & (a[:, :, 3] >= 128)
    a[lit] = (40, 40, 46, 255)
    return Image.fromarray(a, 'RGBA')


def diamond_mask(img):
    a = np.array(img)
    h, w = a.shape[:2]
    yy, xx = np.mgrid[0:h, 0:w]
    a[np.abs(xx - (w - 1) / 2) + np.abs(yy - (h - 1) / 2) > w / 2, 3] = 0
    return Image.fromarray(a, 'RGBA')


# Листы спрайтов: рамки кадров (x, y, w, h) — по разметке листа (фон — бирюзовый).
ENF = 'sprites/nmn-retro-fps-sheets/enforcer_palette.png'
ENF_ROWS = {   # строка листа → 8 рамок (анфас, ¾ влево, профиль влево, ¾ спины, спина, ¾ спины, профиль вправо, ¾ вправо)
    0: [(25, 14, 35, 63), (77, 15, 42, 63), (128, 15, 57, 62), (202, 13, 47, 62), (269, 14, 35, 63), (322, 13, 41, 62), (371, 13, 57, 62), (433, 15, 48, 62)],
    2: [(28, 162, 36, 64), (82, 161, 47, 63), (137, 162, 56, 62), (208, 162, 39, 63), (266, 163, 36, 64), (317, 164, 45, 62), (370, 165, 56, 63), (437, 166, 43, 64)],
    5: [(33, 391, 35, 64), (87, 392, 41, 64), (144, 392, 52, 63), (217, 393, 41, 62), (270, 394, 35, 63), (318, 394, 38, 62), (367, 393, 54, 62), (428, 393, 43, 62)],
}
ENF_DEATH = [(82, 541, 47, 59), (141, 540, 35, 58), (199, 547, 44, 51), (254, 556, 50, 44), (330, 572, 56, 25)]
OFFICER = 'sprites/nmn-retro-fps-sheets/stability_officer_sheet_palette_0.png'
OFFICER_ROW1 = [(40, 99, 38, 66), (88, 102, 42, 65), (151, 102, 33, 64), (203, 101, 38, 64), (257, 101, 39, 63), (314, 98, 40, 63), (379, 96, 34, 65), (426, 95, 38, 66)]
DROID = 'sprites/nmn-retro-fps-sheets/droid_sheet_0.png'
DROID_BG = [CYAN, (79, 79, 79)]
DROID_FLY = [(98, 105, 53, 51), (181, 108, 62, 52), (259, 108, 79, 50), (358, 108, 72, 47), (456, 110, 54, 49)]
DROID_FIRE = [(106, 397, 56, 51), (189, 400, 57, 53), (268, 397, 73, 55), (371, 393, 67, 55), (460, 393, 56, 53)]
DROID_DIE = [(179, 614, 59, 53), (263, 614, 63, 56), (465, 614, 67, 57)]
ITEMS = 'sprites/nmn-retro-fps-sheets/items_paletted.png'
DECO = 'sprites/nmn-retro-fps-sheets/decorations_a_paletted.png'
LAB = 'sprites/mutantleg-lab-sprites/'
LABT = 'textures/mutantleg-lab/'
LAB2 = 'textures/mutantleg-lab2-alpha/'
KNEKKO = 'textures/knekko-oldschool-walls/'
EXPL = 'sprites/fx-explosions/EXPLOSION_ANIMATION_1.png'

ROT5 = [0, 7, 6, 5, 4]     # анфас, ¾ вправо, профиль вправо (как у процедурных тайлов), ¾ спины, спина


def rot5(sheet, boxes, bg, size=(64, 64), k=1, mirror=False, order=ROT5):
    return [frame(from_sheet(sheet, boxes[i], bg, mirror), size, k) for i in order]


def build_art():
    """Возвращает список (номер, имя, картинка, флаги манифеста, файлы склада)."""
    T = Tiles()

    def tex(pic, name, rel, flags='', masked=False):
        im = load(rel)
        if not masked:                                   # сплошная стена: прозрачное — тёмным
            bg = Image.new('RGBA', im.size, (16, 16, 20, 255))
            bg.alpha_composite(im)
            im = bg
        T.append((pic, name, im, flags))

    # стены, полы, потолки (64×64, пиксель-арт knekko и mutantleg)
    tex(0, 'brick', KNEKKO + 'Brick03.png')
    tex(1, 'floor_tile', KNEKKO + 'Tiles09.png')
    tex(2, 'ceil_panel', LABT + 'tile086.png')
    tex(3, 'moss', LABT + 'tile124.png')
    T.append((4, 'sky', seamless_sky('textures/vladislavzh-retro-skies/sky_apocalypse-land_2048x512.png', 0, 512, 256), ''))
    tex(5, 'concrete', LABT + 'tile099.png')
    tex(6, 'planks', LABT + 'tile105.png')
    tex(7, 'metal', LABT + 'tile101.png')
    tex(9, 'grate', LAB2 + 'tile009.png', masked=True)
    poster = load(KNEKKO + 'Brick05.png').crop((14, 6, 50, 42))
    T.append((12, 'poster', place(poster, 64, 64, None, 14), 'sprite'))
    T.append((13, 'rug', diamond_mask(load(LABT + 'tile083.png')), 'sprite'))
    CPT = 'textures/cptdrunkbear-dark-military/'
    lamp, _ = glow_lamp(CPT + 'city_lamppost.png', CPT + 'city_lamppost_emit.png')
    T.append((14, 'lamp', lamp.crop((16, 0, 48, 64)), 'sprite fullbright'))
    barrel = scale(trim(load('textures/cptdrunkbear-dark-military/barrel.png')), 1.5)
    T.append((15, 'barrel', place(barrel, 32, 64), 'sprite'))
    for i, im in enumerate(rot5(OFFICER, OFFICER_ROW1, [CYAN])):
        T.append((16 + i, 'sentry%d' % i, im, 'sprite rot5' if i == 0 else 'sprite'))
    tree = from_sheet(DECO, (134, 528, 89, 127), [CYAN])
    T.append((21, 'tree', place(tree, 128, 128), 'sprite'))
    T.append((22, 'crosshair', crosshair('sprites/hud-crosshairs-keys-icons/crosshairs64.png', (1, 2)), 'sprite'))
    tex(27, 'switch_off', LAB2 + 'tile028.png')
    tex(28, 'switch_on', LAB2 + 'tile029.png')
    tex(29, 'door', LABT + 'door0.png')
    tex(30, 'door_red', LABT + 'door_red.png')
    tex(31, 'door_blue', LABT + 'door_blue.png')
    tex(32, 'crack', LABT + 'tile075.png')
    tex(33, 'rubble', KNEKKO + 'Stone01.png')
    tex(34, 'water', LABT + 'tile127.png')
    tex(35, 'conveyor', LABT + 'tile133.png')
    tex(36, 'telepad', LABT + 'tile128.png')
    tex(37, 'exit', LABT + 'tile050.png')
    T.append((38, 'lamp_broken', dark_lamp(CPT + 'city_lamppost.png', CPT + 'city_lamppost_emit.png').crop((16, 0, 48, 64)), 'sprite'))
    tex(39, 'hazard', LAB2 + 'tile045.png')

    # «пехотинец»: охранник nmn — шаг A, шаг B, выстрел (по 5 ракурсов), боль, 4 кадра смерти
    for base, row in ((40, 0), (45, 2), (50, 5)):
        for i, im in enumerate(rot5(ENF, ENF_ROWS[row], [CYAN])):
            T.append((base + i, 'trooper_%d_%d' % (base, i), im, 'sprite rot5' if i == 0 else 'sprite'))
    T.append((55, 'trooper_pain', frame(from_sheet(ENF, ENF_DEATH[0], [CYAN]), (64, 64)), 'sprite'))
    for i, b in enumerate(ENF_DEATH[1:]):
        T.append((56 + i, 'trooper_die%d' % i, frame(from_sheet(ENF, b, [CYAN]), (64, 64)), 'sprite'))

    # «дрон»: летающий дроид nmn (5 ракурсов на листе; профиль смотрит влево — отражаем)
    for base, boxes in ((60, DROID_FLY), (65, DROID_FIRE)):
        for i, b in enumerate(boxes):
            im = frame(from_sheet(DROID, b, DROID_BG, mirror=True), (64, 64), 0.8, anchor='box', bottom=4)
            T.append((base + i, 'drone_%d_%d' % (base, i), im, 'sprite rot5' if i == 0 else 'sprite'))
    for i, b in enumerate(DROID_DIE):
        im = frame(from_sheet(DROID, b, DROID_BG, mirror=True), (64, 64), 0.8, anchor='box')
        T.append((70 + i, 'drone_die%d' % i, im, 'sprite'))

    # снаряды и эффекты (светятся: fullbright — источники света true color, ADR-0013)
    expl = load(EXPL)
    exf = [trim(expl.crop((32 * i, 0, 32 * i + 32, 32))) for i in range(6)]
    T.append((73, 'puff', place(scale(exf[0], 0.6), 16, 16, None, 2), 'sprite fullbright'))
    T.append((74, 'rocket', place(scale(trim(load(LAB + 'fireball0.png')), 0.5), 32, 32, None, 4), 'sprite fullbright'))
    T.append((75, 'plasma', place(scale(trim(load(LAB + 'plasmball.png')), 0.6), 32, 32, None, 2), 'sprite fullbright'))
    T.append((76, 'grenade', place(scale(trim(load(LAB + 'grenade.png')), 0.5), 16, 16), 'sprite'))
    for i in range(4):
        T.append((77 + i, 'explosion%d' % i, place(scale(exf[i + 1], 2), 64, 64, None, 4), 'sprite fullbright'))
    T.append((81, 'debris', place(scale(trim(load(LAB + 'scrap0.png')), 0.3), 16, 16), 'sprite'))

    # предметы: набор nmn и LAB, крупнейшая сторона — около 24 px (тайл 32×32, как у процедурных)
    def item(pic, name, im, size=24):
        k = min(1.0, size / max(im.width, im.height))
        T.append((pic, name, place(scale(im, k), 32, 32), 'sprite'))
    item(82, 'health', from_sheet(ITEMS, (149, 95, 16, 22), [CYAN]), 18)
    item(83, 'medkit', from_sheet(ITEMS, (312, 95, 31, 24), [CYAN]))
    item(84, 'armor', from_sheet(ITEMS, (27, 87, 46, 34), [CYAN]), 26)
    item(85, 'ammo_pistol', from_sheet(ITEMS, (267, 34, 12, 17), [CYAN]), 16)
    item(86, 'ammo_rockets', from_sheet(ITEMS, (249, 4, 59, 23), [CYAN]), 28)
    item(87, 'ammo_grenades', trim(load(LAB + 'i_grenade.png')), 18)
    item(88, 'weapon_launcher', trim(load(LAB + 'i_nuker.png')), 28)
    item(89, 'weapon_grenades', trim(load(LAB + 'crate.png')), 22)
    item(90, 'key_red', trim(load(LAB + 'i_keyred.png')), 20)
    item(91, 'key_blue', trim(load(LAB + 'i_keyblue.png')), 20)

    # оружие в руках (LAB): тайл выше 64 px движок рисует 1:1, низом к краю экрана (game_ui.c)
    def view(pic, name, rel):
        im = load(LAB + rel)
        T.append((pic, name, place(im, 128, 128), 'sprite'))
    view(92, 'view_pistol', 'gun2.png')
    view(93, 'view_pistol_fire', 'gun2b.png')
    view(94, 'view_launcher', 'gun1a.png')
    view(95, 'view_launcher_fire', 'gun1b.png')
    view(96, 'view_grenade', 'gun3.png')
    view(97, 'view_grenade_throw', 'gun3c.png')

    # DEVLOG #054: портал над площадкой телепорта — 4 кадра, рисует этот скрипт (своя графика)
    for k in range(4):
        _USED.append('(своя графика: make_content.py, portal_frame)')
        T.append((98 + k, 'portal%d' % k, portal_frame(k), 'sprite fullbright'))
    return T


def portal_frame(k):
    """Портал 64×64, кадр k: восемь ломаных разрядов сходятся от кольца к яркой точке в центре,
    вокруг — голубая дымка и пунктир кольца. Игра рисует его спрайтом-полом, полупрозрачным."""
    import math
    import random
    from PIL import ImageDraw
    rnd = random.Random(5400 + k)
    S = 4                                          # рисуем ×4 и уменьшаем: ровные линии без «лесенки»
    big = Image.new('RGBA', (64 * S, 64 * S), (0, 0, 0, 0))
    d = ImageDraw.Draw(big)
    c = 32 * S
    # дымка: редкие искры, гуще к центру
    for y in range(64):
        for x in range(64):
            r2 = (x - 31.5) ** 2 + (y - 31.5) ** 2
            if r2 < 26 * 26 and rnd.random() * 760 > r2:
                d.rectangle((x * S, y * S, x * S + S - 1, y * S + S - 1), fill=(70, 120, 235, 255))
    # кольцо: пунктир, сдвинутый на кадр
    for i in range(24):
        a0 = (i * 15 + k * 4) * math.pi / 180
        a1 = a0 + 9 * math.pi / 180
        d.arc((c - 28 * S, c - 28 * S, c + 28 * S, c + 28 * S), math.degrees(a0), math.degrees(a1),
              fill=(90, 200, 255, 255) if i % 2 else (60, 120, 240, 255), width=S + S // 2)
    # разряды: от кольца к центру ломаной, смещение поперёк гаснет к концам
    arcs = []
    for i in range(8):
        if i >= 4 and (i + k) % 4 == 3:
            continue
        ang = (i * 45 + rnd.uniform(-12, 12) + k * 5) * math.pi / 180
        ca, sa = math.cos(ang), math.sin(ang)
        pts = []
        n = 8
        for j in range(n + 1):
            t = j / n
            r = 27 * (1 - t)
            off = 0 if j in (0, n) else rnd.uniform(-3.2, 3.2) * math.sin(math.pi * t)
            pts.append((c + (ca * r - sa * off) * S, c + (sa * r + ca * off) * S))
        arcs.append(pts)
    for pts in arcs:
        d.line(pts, fill=(80, 220, 255, 255), width=3 * S, joint='curve')
    for pts in arcs:
        d.line(pts, fill=(225, 250, 255, 255), width=S + S // 2, joint='curve')
    d.ellipse((c - 5 * S, c - 5 * S, c + 5 * S, c + 5 * S), fill=(150, 235, 255, 255))
    d.ellipse((c - 3 * S, c - 3 * S, c + 3 * S, c + 3 * S), fill=(255, 255, 245, 255))
    return big.resize((64, 64), Image.BOX)


def write_art():
    art = os.path.join(OUT, 'art')
    os.makedirs(art, exist_ok=True)
    for f in os.listdir(art):
        if f.endswith('.tga'):
            os.remove(os.path.join(art, f))
    lines = ['# base.tiles — манифест tilepack базового контента (делает game/content/src/make_content.py).',
             '# Номер тайла (world/bn_pics.h) → картинка art/*.tga и флаги; пакет — content/base.bntiles.',
             '# Тайлы, которых здесь нет (8 «нет арта», 10 стекло, 11 зеркало, 23 экран камеры, 24 панель HUD,',
             '# 25–26 маркеры редактора), остаются процедурными.']
    src = ['kind\tid\tname\tsource (assets/library/)']
    for pic, name, img, flags, used in build_art():
        fn = '%03d_%s.tga' % (pic, name)
        harden(img).save(os.path.join(art, fn), compression='tga_rle')
        lines.append(('%d art/%s %s' % (pic, fn, flags)).rstrip())
        src.append('tile\t%d\t%s\t%s' % (pic, name, ', '.join(used)))
    with open(os.path.join(OUT, 'base.tiles'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(lines) + '\n')
    with open(os.path.join(OUT, 'sources_tiles.tsv'), 'w', encoding='utf-8', newline='\n') as f:
        f.write('\n'.join(src) + '\n')
    print('art: %d tiles' % (len(lines) - 4))


if __name__ == '__main__':
    what = sys.argv[1] if len(sys.argv) > 1 else 'all'
    if what in ('all', 'art'):
        write_art()
    if what in ('all', 'sounds'):
        sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
        import make_sounds  # noqa: E402  (рядом: звуки и музыка)
        make_sounds.write_sounds(LIB, OUT)
