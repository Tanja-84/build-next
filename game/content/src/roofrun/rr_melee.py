"""rr_melee.py — мачете и пожарный топор пака ROOFRUN в руках (DEVLOG #061): риги MeleeRig_machete и MeleeRig_fire_axe
игрока пака (Arena/Prefabs/Player_Arena.prefab: руки Manny под ViewModel, оружие — в правой кисти), клипы
Demo/WeaponRigs/Melee/<оружие>/*.anim (как MeleeAbility пака: достать, покой, три лёгких удара — справа, слева, сверху,
сильный — замах, удержание, удар; блок — вход, держит, принял удар).

Аргументы: корень RoofrunArena/, оружие (machete, fire_axe), каталог вывода, [--only посл,посл] [--preview]
[--item файл.png,tw,th,ширина] (предмет на карте для rr_items.py --melee-raw, вместо кадров в руках).
Вывод — как у rr_guns.py: raw_<оружие>_<посл>_<kk>.png (1704×960, прозрачный фон) и meta_<оружие>_<посл>.json (время
клипа, кончик лезвия на экране). Камера — глаз ViewModel, взгляд вдоль +Z, угол 60° (viewModelFov пака). Длины
последовательностей в игре — game/scripts/weapons.lua (по MeleeAbility пака)."""
import sys, os, math, json
sys.path.insert(0, os.path.dirname(__file__))
import bpy, mathutils, numpy as np
from bpy_extras.object_utils import world_to_camera_view
import rr_render as RR, rr_unity as U

R, KIND, OUT = sys.argv[1], sys.argv[2], sys.argv[3]
os.makedirs(OUT, exist_ok=True)
ONLY = set(sys.argv[sys.argv.index('--only') + 1].split(',')) if '--only' in sys.argv else None
PREVIEW = '--preview' in sys.argv
MX = RR.MX
NODE = {'machete': 'Machete', 'fire_axe': 'FireAxe'}[KIND]
# длины клипов MeleeAbility пака (Player_Arena.prefab: oneHand / twoHand), с
LEN = {'machete': dict(equip=0.35, light=(0.55, 0.55, 0.7), wind=0.3, release=0.6, block_in=0.15, block_hit=0.3),
       'fire_axe': dict(equip=0.4, light=(0.75, 0.75, 0.9), wind=0.4, release=0.7, block_in=0.15, block_hit=0.3)}[KIND]

bpy.ops.wm.read_factory_settings(use_empty=True)
pp = U.Prefab(R + 'Arena/Prefabs/Player_Arena.prefab')
eye = pp.find('ViewModel')
rig_node = pp.find('MeleeRig_' + KIND)
arms_node = pp.find('Arms', under=rig_node)
weapon_node = pp.find(KIND, under=arms_node)
tip_node = pp.find('BladeTip', under=weapon_node)
skin = RR.Skin(pp, R + 'Demo/Arms/SK_RoofrunArms_Manny.fbx', arms_node, eye, twist=True)

# оружие: сетки FBX по именам узлов префаба под узлом оружия (как детали ствола в rr_gun.GunRig)
before = set(bpy.data.objects)
bpy.ops.import_scene.fbx(filepath=R + 'Kit/Art/Weapons/%s/%s.fbx' % (KIND, KIND))
objs = [o for o in bpy.data.objects if o not in before]
parts = {}
for o in objs:
    if o.type != 'MESH':
        continue
    f = pp.find(o.name, under=weapon_node) or pp.find(NODE, under=weapon_node)
    parts[o.name] = (o, f, np.array([v.co[:] for v in o.data.vertices]))
for o in objs:
    if o.type == 'MESH':
        o.parent = None
        o.matrix_world = mathutils.Matrix.Identity(4)
for o in objs:
    if o.type != 'MESH' and o.name in bpy.data.objects:
        bpy.data.objects.remove(o, do_unlink=True)
print('[melee] %s: parts %s' % (KIND, {n: (f is not None) for n, (o, f, ml) in parts.items()}), flush=True)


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


glove = mat('glove', R + 'Kit/Art/Arms/glove_base.png', 0.7)
sleeve = mat('sleeve', (0.16, 0.17, 0.12, 1), 0.9)
metal = mat('metal', (0.55, 0.55, 0.57, 1), 0.35)
me = skin.mesh.data
for i, m in enumerate(me.materials):
    me.materials[i] = {'Glove': glove, 'Sleeve': sleeve}.get(m.name.split('.')[0], metal)
# текстур оружия в паке нет (FBX ссылается на machete_base.png, fire_axe_base.png вне пака): материалы по частям — по
# узлам префаба в позе покоя: у мачете рукоять (у GripR) — чёрная резина, остальное — сталь; у топора головка (у
# HeadCenter) — красная, её лезвие (у BladeStart…BladeEnd) — сталь, топорище — жёлтый стеклопластик
steel = mat('steel', (0.72, 0.73, 0.75, 1), 0.32, 0.55)     # сталь не чернее: окружение рендера тёмное
rubber = mat('rubber', (0.035, 0.035, 0.04, 1), 0.65)
red = mat('red', (0.55, 0.04, 0.03, 1), 0.45, 0.2)
shaft = mat('shaft', (0.78, 0.6, 0.12, 1), 0.5)


def place(w):
    for n, (o, f, ml) in parts.items():
        if f is None:
            continue
        Wm = MX @ w[f] @ MX
        v = (Wm[:3, :3] @ ml.T).T + Wm[:3, 3]
        o.data.vertices.foreach_set('co', v.astype(np.float32).ravel())
        o.data.update()


w0 = skin.apply([(arms_node, U.Clip(R + 'Demo/WeaponRigs/Melee/%s/Idle.anim' % KIND), 0.0)])
place(w0)
node_pos = {n: (MX @ w0[pp.find(n, under=weapon_node)])[:3, 3] for n in ('GripR', 'HeadCenter', 'BladeStart', 'BladeEnd')
            if pp.find(n, under=weapon_node) in w0}
# ось топорища (длинная ось сетки в позе покоя) — к головке: головка — всё, что от HeadCenter к концу и не дальше
# HEAD_BACK по топорищу назад (лезвие, клюв, обух и втулка на топорище)
HEAD_BACK = 0.13
allv = np.concatenate([np.array([o.data.vertices[i].co[:] for i in range(len(o.data.vertices))]) for o, f, ml in parts.values()])
_, _, vt0 = np.linalg.svd(allv - allv.mean(0), full_matrices=False)
shaft_ax = vt0[0]
if 'HeadCenter' in node_pos and np.dot(node_pos['HeadCenter'] - allv.mean(0), shaft_ax) < 0:
    shaft_ax = -shaft_ax
for n, (o, f, ml) in parts.items():
    me_ = o.data
    me_.materials.clear()
    for m_ in ((steel, rubber) if KIND == 'machete' else (shaft, red, steel)):
        me_.materials.append(m_)
    for poly in me_.polygons:
        c = np.array(poly.center[:])
        if KIND == 'machete':
            poly.material_index = 1 if np.linalg.norm(c - node_pos['GripR']) < 0.075 else 0
        else:
            hc = node_pos.get('HeadCenter')
            near_head = hc is not None and float(np.dot(c - hc, shaft_ax)) > -HEAD_BACK
            a, b = node_pos.get('BladeStart'), node_pos.get('BladeEnd')
            edge = False
            if near_head and a is not None and b is not None:
                ab = b - a; u = float(np.clip(np.dot(c - a, ab) / (np.dot(ab, ab) + 1e-9), 0, 1))
                edge = np.linalg.norm(c - (a + ab * u)) < 0.025
            poly.material_index = 2 if edge else (1 if near_head else 0)

ITEM = sys.argv[sys.argv.index('--item') + 1].split(',') if '--item' in sys.argv else None
if ITEM:
    # DEVLOG #061: предмет на карте (rr_items.py --melee-raw): оружие без рук в позе покоя, плашмя к камере (ось длины —
    # вправо, к кончику; толщина — к камере), ортокамера, кадр tw×th точек по 8 px, ширина предмета — wpx точек, низ —
    # на 2 точки выше края. ITEM = файл, tw, th, wpx
    out_png, tw, th, wpx = ITEM[0], int(ITEM[1]), int(ITEM[2]), int(ITEM[3])
    skin.mesh.hide_render = True
    vs = np.concatenate([np.array([o.matrix_world @ v.co for v in o.data.vertices]) for o, f, ml in parts.values()])
    c0 = vs.mean(0)
    _, _, vt = np.linalg.svd(vs - c0, full_matrices=False)
    ax, up, nz = vt[0], vt[1], vt[2]
    tipw = (MX @ w0[tip_node])[:3, 3] if tip_node in w0 else (node_pos.get('HeadCenter') if KIND == 'fire_axe' else None)
    if tipw is not None and np.dot(tipw - c0, ax) < 0:
        ax = -ax
    if KIND == 'fire_axe' and 'HeadCenter' in node_pos and np.dot(node_pos['HeadCenter'] - c0, up) < 0:
        up = -up
    nz = np.cross(ax, up)
    pr = (vs - c0) @ np.stack([ax, up]).T
    L = pr[:, 0].max() - pr[:, 0].min()
    sc = bpy.context.scene
    sc.render.engine = 'CYCLES'; sc.cycles.samples = 48; sc.cycles.use_denoising = False
    sc.render.resolution_x, sc.render.resolution_y = tw * 8, th * 8
    sc.render.film_transparent = True
    sc.world = bpy.data.worlds.new('w'); sc.world.use_nodes = True
    sc.world.node_tree.nodes['Background'].inputs['Strength'].default_value = 0.7
    cam_d = bpy.data.cameras.new('icam'); cam_d.type = 'ORTHO'
    cam_d.ortho_scale = L * tw / wpx
    icam = bpy.data.objects.new('icam', cam_d); sc.collection.objects.link(icam); sc.camera = icam
    oh = cam_d.ortho_scale * th / tw
    mid = c0 + ax * (pr[:, 0].max() + pr[:, 0].min()) / 2
    ymin = pr[:, 1].min()
    centre = mid + up * (ymin + oh / 2 - oh * 2.0 / th)
    rot = mathutils.Matrix((list(ax), list(up), list(nz))).transposed()
    icam.matrix_world = mathutils.Matrix.Translation(mathutils.Vector(centre + nz * 3.0)) @ rot.to_4x4()

    def ilight(name, energy, d):
        l = bpy.data.lights.new(name, 'SUN'); l.energy = energy
        o = bpy.data.objects.new(name, l); sc.collection.objects.link(o)
        o.rotation_euler = mathutils.Vector(d).normalized().to_track_quat('-Z', 'Y').to_euler()

    ilight('key', 3.5, tuple(-nz * 0.8 - up * 0.6 + ax * 0.3)); ilight('fill', 1.2, tuple(-nz * 0.6 + up * 0.3 - ax * 0.4))
    sc.render.filepath = out_png
    bpy.ops.render.render(write_still=True)
    print('[melee] item', KIND, out_png, 'length %.3f' % L, flush=True)
    sys.exit(0)

cam = RR.Rig.camera(None, 60.0, (0.0, 0.0, 0.0), 0.0)          # viewModelFov пака — 60°
sc = bpy.context.scene
sc.render.engine = 'CYCLES'; sc.cycles.samples = 8 if PREVIEW else 32; sc.cycles.use_denoising = False
sc.render.resolution_x, sc.render.resolution_y = (426, 240) if PREVIEW else (1704, 960)
sc.render.film_transparent = True
sc.world = bpy.data.worlds.new('w'); sc.world.use_nodes = True
sc.world.node_tree.nodes['Background'].inputs['Strength'].default_value = 0.45


def light(name, energy, d):
    l = bpy.data.lights.new(name, 'SUN'); l.energy = energy
    o = bpy.data.objects.new(name, l); sc.collection.objects.link(o)
    o.rotation_euler = mathutils.Vector(d).normalized().to_track_quat('-Z', 'Y').to_euler()


light('key', 3.4, (-0.45, -0.75, 0.5)); light('fill', 1.0, (0.6, -0.2, 0.8)); light('rim', 1.4, (0.0, -0.3, -1.0))

P = R + 'Demo/WeaponRigs/Melee/%s/' % KIND
cache = {}


def clip(n):
    if n not in cache:
        cache[n] = U.Clip(P + n + '.anim')
    return cache[n]


def lin(length, n, end=False):
    return [length * k / ((n - 1) if end else n) for k in range(n)]


def seq(name, times):
    return [dict(clip=name, t=t) for t in times]


L = LEN
SEQ = {
    'equip': seq('Equip', lin(L['equip'], 6, True)),
    'idle': seq('Idle', lin(clip('Idle').length or 2.0, 6)),
    'light1': seq('Light1', lin(L['light'][0], 9, True)),
    'light2': seq('Light2', lin(L['light'][1], 9, True)),
    'light3': seq('Light3', lin(L['light'][2], 10, True)),
    'heavy_wind': seq('HeavyWind', lin(L['wind'], 4, True)),
    'heavy_hold': seq('HeavyHold', lin(clip('HeavyHold').length or 0.5, 2)),
    'heavy': seq('HeavyRelease', lin(L['release'], 8, True)),
    'block_in': seq('BlockIn', lin(L['block_in'], 2, True)),
    'block': seq('Block', lin(clip('Block').length or 0.5, 2)),
    'block_hit': seq('BlockHit', lin(L['block_hit'], 4, True)),
}


def screen(p_unity):
    c = world_to_camera_view(sc, cam, mathutils.Vector((-p_unity[0], p_unity[1], p_unity[2])))
    return [round(c.x, 5), round(1.0 - c.y, 5), round(c.z, 4)]


for name, frames in SEQ.items():
    if ONLY and name not in ONLY:
        continue
    meta = []
    for k, fr in enumerate(frames):
        w = skin.apply([(arms_node, clip(fr['clip']), fr['t'])])
        place(w)
        m = {'t': round(fr['t'], 4), 'clip': fr['clip']}
        if tip_node in w:
            m['tip'] = screen(w[tip_node][:3, 3])
        sc.render.filepath = OUT + '/raw_%s_%s_%02d.png' % (KIND, name, k)
        bpy.ops.render.render(write_still=True)
        meta.append(m)
    json.dump(meta, open(OUT + '/meta_%s_%s.json' % (KIND, name), 'w'), indent=1)
    print('[rr] %s %s: %d frames' % (KIND, name, len(meta)), flush=True)
print('[rr] done', KIND, flush=True)
