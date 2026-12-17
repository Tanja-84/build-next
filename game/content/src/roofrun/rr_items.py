"""rr_items.py — предметы в мире для стволов пака ROOFRUN (M15.8, DEVLOG #058): стволы (Kit/Art/Weapons) и патроны к
ним (магазины тех же моделей, ящик ammo_can, гильзы shell12) → спрайты 32×32 BN_PIC_ITEM_* и BN_PIC_AMMO_* (3200…3211,
src/world/bn_pics.h): вид сбоку чуть сверху, дуло вправо, низ — у нижнего края, под предметом — тень в одну строку.
Плотность точек — как у предметов базового контента (32 точки при xrepeat 32 — 256 единиц, ~8 единиц на точку): стволы —
тайлы 64×16 (длинные почти в настоящую длину), патроны — 32×32.

Рендер 256×256 (Cycles, ортокамера) → усреднение 8×8 → жёсткая альфа, тёмный контур (rr_pixel) → ближайший цвет
палитры игры (Lab) → TGA с палитрой (255 — прозрачный). Ширина предмета в точках задана своя: стволы — около
настоящей длины, пистолет и патроны — крупнее (в настоящем масштабе пистолет был бы в 9 точек, гильза — в 3).

Аргументы: корень RoofrunArena/, палитра (JSON 256×RGB), каталог game/content, [--preview DIR].
Кладёт art/roofrun/items/*.tga и заменяет в roofrun.tiles строки 3200…3211 (запускать после rr_tiles.py)."""
import sys, os, json, math, glob
import numpy as np
import bpy, mathutils
from PIL import Image
sys.path.insert(0, os.path.dirname(__file__))
import rr_pixel as PX

R, PALF, CONTENT = sys.argv[1:4]
PREVIEW = sys.argv[sys.argv.index('--preview') + 1] if '--preview' in sys.argv else None
# DEVLOG #061: мачете и топор — готовый рендер rr_melee.py --item (у пака нет их текстур: материалы — по частям там)
MELEE_RAW = sys.argv[sys.argv.index('--melee-raw') + 1] if '--melee-raw' in sys.argv else None
PAL = np.array(json.load(open(PALF)), np.float64)
K = 8                                                 # запас рендера

WPN = 'Kit/Art/Weapons/'
GREN = 'Kit/Art/Props/grenade_frag/'
# номер: (имя, FBX, текстура, что брать: None — всё, иначе имя сетки; копий; ширина в точках[; поворот XYZ; тайл; тень])
ITEMS = [
    (3200, 'shotgun', WPN + 'shotgun/v2/shotgun_v2.fbx', WPN + 'shotgun/v2/shotgun_v2_base.jpg', None, 1, 50),
    (3201, 'smg', WPN + 'smg/v2/smg_v2.fbx', WPN + 'smg/v2/smg_v2_base.jpg', None, 1, 34),
    (3202, 'rifle', WPN + 'rifle/v2/rifle_v2.fbx', WPN + 'rifle/v2/rifle_v2_base.jpg', None, 1, 44),
    (3203, 'kr47', WPN + 'kr47/kr47.fbx', WPN + 'kr47/kr47_base.jpg', None, 1, 46),
    (3204, 'sniper', WPN + 'sniper/v2/sniper_v2.fbx', WPN + 'sniper/v2/sniper_v2_base.jpg', None, 1, 58),
    (3205, 'p19', WPN + 'p19/p19.fbx', WPN + 'p19/p19_base.jpg', None, 1, 15),
    (3206, 'ammo_shells', WPN + 'projectiles/shell12.fbx', WPN + 'projectiles/shell12_base.jpg', None, 4, 15, (math.pi / 2, 0, 0)),
    (3207, 'ammo_smg', WPN + 'smg/v2/smg_v2.fbx', WPN + 'smg/v2/smg_v2_base.jpg', 'Mag', 2, 13),
    (3208, 'ammo_ar', 'Kit/Art/Props/ammo_can/ammo_can.fbx', 'Kit/Art/Props/ammo_can/ammo_can_base.jpg', None, 1, 20, (0, 0, math.pi / 2)),
    (3209, 'ammo_kr', WPN + 'kr47/kr47.fbx', WPN + 'kr47/kr47_base.jpg', 'Mag', 2, 16),
    (3210, 'ammo_sniper', WPN + 'sniper/v2/sniper_v2.fbx', WPN + 'sniper/v2/sniper_v2_base.jpg', 'Mag', 2, 14),
    (3211, 'ammo_p19', WPN + 'p19/p19.fbx', WPN + 'p19/p19_base.jpg', 'Mag', 2, 14),
    # граната пака поверх базовых тайлов (пакет roofrun грузится после base): снаряд в полёте (корпус без чеки и
    # рычага, 16×16, без тени), ящик патронов (две) и «оружие» (три)
    (76, 'grenade', GREN + 'grenade_frag.fbx', GREN + 'grenade_frag_base.jpg', 'Body', 1, 9, (0, 0, 0), (16, 16), False),
    (87, 'ammo_grenades', GREN + 'grenade_frag.fbx', GREN + 'grenade_frag_base.jpg', None, 2, 16),
    (89, 'weapon_grenades', GREN + 'grenade_frag.fbx', GREN + 'grenade_frag_base.jpg', None, 3, 22),
]
if MELEE_RAW:            # номер, имя, рендер, тайл (64×16 и 64×32; ширина предмета — в rr_melee.py --item)
    ITEMS += [(4002, 'machete', None, MELEE_RAW + '/item_machete.png', None, 1, 34, (0, 0, 0), (64, 16)),
              (4003, 'fire_axe', None, MELEE_RAW + '/item_fire_axe.png', None, 1, 46, (0, 0, 0), (64, 32))]
EL = math.radians(14.0)                                 # камера чуть сверху


def mat(name, src, rough, metal=0.0):
    m = bpy.data.materials.new(name); m.use_nodes = True
    b = m.node_tree.nodes['Principled BSDF']
    if isinstance(src, str):
        t = m.node_tree.nodes.new('ShaderNodeTexImage'); t.image = bpy.data.images.load(src)
        m.node_tree.links.new(t.outputs['Color'], b.inputs['Base Color'])
    else:
        b.inputs['Base Color'].default_value = src
    b.inputs['Roughness'].default_value = rough
    b.inputs['Metallic'].default_value = metal
    return m


def bbox(objs):
    pts = [o.matrix_world @ mathutils.Vector(c) for o in objs for c in o.bound_box]
    return (mathutils.Vector([min(p[i] for p in pts) for i in range(3)]),
            mathutils.Vector([max(p[i] for p in pts) for i in range(3)]))


def render(fbx, tex, part, copies, width_px, rot, tw, th, out):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=R + fbx)
    meshes = [o for o in bpy.data.objects if o.type == 'MESH']
    for o in meshes:                                    # у дробовика — гильза для перезарядки в руках
        if o.name.startswith('ShellProp'):
            o.hide_render = True
    if part:                                            # только эта деталь (магазин): остальное — прочь
        for o in meshes:
            if o.name != part:
                o.hide_render = True
    meshes = [o for o in meshes if not o.hide_render]
    root = bpy.data.objects.new('root', None); bpy.context.scene.collection.objects.link(root)
    for o in meshes:
        if part or o.parent is None or o.parent.type != 'MESH':
            mw = o.matrix_world.copy(); o.parent = root; o.matrix_world = mw
    root.rotation_euler = rot
    bpy.context.view_layer.update()
    body = mat('body', R + tex, 0.5, 0.2)
    glass = mat('glass', (0.05, 0.08, 0.1, 1), 0.1)
    for o in meshes:
        if not o.data.materials:
            o.data.materials.append(body)
        for i, m in enumerate(o.data.materials):
            o.data.materials[i] = glass if m and m.name.startswith('Lens') else body
    # длинная ось — вдоль Y (дуло к −Y): у стволов пака так и есть; ящик повёрнут, гильза поставлена стоймя
    lo, hi = bbox(meshes)
    size = hi - lo
    if copies > 1:                                      # копии рядом по Y: магазины, гильзы, гранаты (все детали)
        orig = list(meshes)
        step = size.y * (1.15 if part else 1.3)
        for k in range(1, copies):
            for src in orig:
                c = src.copy(); bpy.context.scene.collection.objects.link(c)
                c.parent = None
                c.matrix_world = mathutils.Matrix.Translation((0.0, -step * k, 0.0)) @ src.matrix_world
                meshes.append(c)
        bpy.context.view_layer.update()
        lo, hi = bbox(meshes)
        size = hi - lo
    sc = bpy.context.scene
    sc.render.engine = 'CYCLES'; sc.cycles.samples = 48; sc.cycles.use_denoising = False
    sc.render.resolution_x, sc.render.resolution_y = tw * K, th * K
    sc.render.film_transparent = True
    sc.world = bpy.data.worlds.new('w'); sc.world.use_nodes = True
    sc.world.node_tree.nodes['Background'].inputs['Strength'].default_value = 0.7
    # камера с −X смотрит на +X: право кадра — −Y (дуло вправо), верх — +Z; чуть сверху
    cam_d = bpy.data.cameras.new('cam'); cam_d.type = 'ORTHO'
    L = max(size.y, 1e-3)
    cam_d.ortho_scale = L * tw / width_px                # по ширине (ширина ≥ высоты)
    cam = bpy.data.objects.new('cam', cam_d); sc.collection.objects.link(cam); sc.camera = cam
    c = (lo + hi) / 2
    fwd = mathutils.Vector((math.cos(EL), 0.0, -math.sin(EL)))
    cam.location = c - fwd * 5.0
    cam.rotation_euler = fwd.to_track_quat('-Z', 'Y').to_euler()
    bpy.context.view_layer.update()
    # низ предмета (в проекции) — на 2 px выше нижнего края; центр по горизонтали
    up = cam.matrix_world.to_3x3() @ mathutils.Vector((0, 1, 0))
    pts = [o.matrix_world @ mathutils.Vector(v) for o in meshes for v in o.bound_box]
    ymin = min((p - c).dot(up) for p in pts)
    oh = cam_d.ortho_scale * th / tw
    want = -oh / 2 + oh * 2.0 / th
    cam.location += up * (ymin - want)

    def light(name, energy, d):
        l = bpy.data.lights.new(name, 'SUN'); l.energy = energy
        o = bpy.data.objects.new(name, l); sc.collection.objects.link(o)
        o.rotation_euler = mathutils.Vector(d).normalized().to_track_quat('-Z', 'Y').to_euler()

    light('key', 3.5, (0.6, -0.4, -0.7)); light('fill', 1.2, (0.7, 0.6, -0.2)); light('rim', 1.5, (-0.5, 0.0, -0.3))
    sc.render.filepath = out
    bpy.ops.render.render(write_still=True)


def lab(rgb):
    c = rgb / 255.0
    c = np.where(c > 0.04045, ((c + 0.055) / 1.055) ** 2.4, c / 12.92)
    M = np.array([[0.4124, 0.3576, 0.1805], [0.2126, 0.7152, 0.0722], [0.0193, 0.1192, 0.9505]])
    xyz = c @ M.T / np.array([0.9505, 1.0, 1.089])
    f = np.where(xyz > 0.008856, np.cbrt(xyz), 7.787 * xyz + 16 / 116)
    return np.stack([116 * f[..., 1] - 16, 500 * (f[..., 0] - f[..., 1]), 200 * (f[..., 1] - f[..., 2])], -1)


PAL_LAB = lab(PAL)
TGA_PAL = PAL.astype(np.uint8).copy()
TGA_PAL[255] = (255, 0, 255)                          # прозрачный (tga.c: пурпур)
CAND = np.arange(240)                                 # без светящихся


def to_palette(img):
    a = np.asarray(img).astype(np.float64)
    op = a[..., 3] >= 128
    out = np.full(a.shape[:2], 255, np.uint8)
    if op.any():
        d = ((lab(a[op][:, :3])[:, None, :] - PAL_LAB[CAND][None]) ** 2).sum(-1)
        out[op] = CAND[d.argmin(1)]
    return out


raw = (PREVIEW or CONTENT + '/../../build') + '/items_raw'
os.makedirs(raw, exist_ok=True)
art = CONTENT + '/art/roofrun/items'
os.makedirs(art, exist_ok=True)
for f in glob.glob(art + '/*.tga'):
    os.remove(f)
shadow = int(((lab(np.array([[24.0, 24.0, 28.0]]))[:, None, :] - PAL_LAB[CAND][None]) ** 2).sum(-1).argmin(1)[0])
lines = ['# предметы стволов пака (M15.8, DEVLOG #058): rr_items.py; номера — BN_PIC_ITEM_SHOTGUN…BN_PIC_AMMO_P19, граната 76, 87, 89;'
         ' DEVLOG #061: мачете 4002, топор 4003']
PICS = {it[0] for it in ITEMS}
tiles = []
for it in ITEMS:
    pic, name, fbx, tex, part, copies, wpx = it[:7]
    out = raw + '/%s.png' % name
    tw, th = it[8] if len(it) > 8 else (64, 16) if pic >= 3200 and not name.startswith('ammo') else (32, 32)
    if fbx is None:
        out = tex                                        # DEVLOG #061: готовый рендер
    else:
        render(fbx, tex, part, copies, wpx, it[7] if len(it) > 7 else (0, 0, 0), tw, th, out)
    img = PX.stylize([PX.down4(Image.open(out), K)], colors=0, outline=0.35, sharpen=0.4)[0]
    ind = to_palette(img)
    ys, xs = np.nonzero(ind[:th - 1] != 255)
    if len(xs) and (len(it) <= 9 or it[9]):          # тень: строка под предметом, на ширину низа
        low = ys >= (0 if 3200 <= pic and not name.startswith('ammo') else ys.max() - 3)   # ствол — во всю длину
        x0, x1 = xs[low].min(), xs[low].max()
        ind[th - 1, max(0, x0 - 1):min(tw, x1 + 2)] = shadow
    t = Image.fromarray(ind, 'P'); t.putpalette(TGA_PAL.ravel().tolist())
    fn = '%04d_%s.tga' % (pic, name)
    t.save(art + '/' + fn, compression='tga_rle')
    lines.append('%d art/roofrun/items/%s sprite' % (pic, fn))
    rgba = np.zeros((th, tw, 4), np.uint8); opq = ind != 255
    rgba[opq, :3] = TGA_PAL[ind[opq]]; rgba[opq, 3] = 255
    tiles.append(Image.fromarray(rgba, 'RGBA'))

man = CONTENT + '/roofrun.tiles'
keep = []
for ln in open(man).read().splitlines():
    t = ln.split()
    if ln.startswith('# предметы стволов пака'):
        continue
    if t and t[0].isdigit() and int(t[0]) in PICS:
        continue
    keep.append(ln)
open(man, 'w').write('\n'.join(keep + lines) + '\n')
print('[items] %d tiles' % len(tiles))
if PREVIEW:
    sh = Image.new("RGBA", (64 * 6 * 4, 32 * 6 * ((len(tiles) + 3) // 4)), (70, 76, 84, 255))
    for i, im in enumerate(tiles):
        sh.alpha_composite(im.resize((im.width * 6, im.height * 6), Image.NEAREST),
                           ((i % 4) * 64 * 6, (i // 4) * 32 * 6 + (32 - im.height) * 6))
    sh.save(PREVIEW + '/items_sheet.png')
