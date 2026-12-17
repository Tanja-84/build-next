"""rr_hero.py — герой пака ROOFRUN (M15.7, DEVLOG #059): тело игрока в зеркале и для других игроков сетевой игры.
Модель Tripo `hero_commando` (вид A, как у `Player_Arena.prefab`) и клипы ARDY героя `h_*` (оба на скелете Mixamo) →
кадры спрайта ROT5, как у зомби (rr_zombie.py): 5 ракурсов, ортокамера 8° сверху, 512×512 → тайл 128×128.

Как слои аниматора `HeroBody.controller` пака: ноги и бёдра — из клипа движения (покой, бег, присед, прыжок), корпус
и руки — из клипа оружия (DEVLOG #065: во всех позах `h_rifle_aim` / `h_pistol_aim` — ствол прямо, как у игрока;
`*_lowready` больше не берётся); без оружия —
всё тело из клипа движения. Ствол в руке — модель пака (`rifle_v2`, `pistol_v2`): точка `GripR` модели — в ладони
правой руки, ствол — от правой ладони к левой (у винтовки) или по кисти (у пистолета), «верх» — к небу.

Семейства (по стволу в руках): rifle (длинные), pistol, none (граната, без оружия). Позы каждого: стоит, бег ×6,
присел, огонь (прицел), в воздухе — по 5 ракурсов; общие: пинок (5 ракурсов) и гибель навзничь (7 кадров, один
ракурс). Номера кадров — rr_htiles.py.

Аргументы: корень RoofrunArena/, выход, [--only семейство,…] [--test].
Вывод: hraw_<семейство>_<поза>_<kk>_<r>.png и hmeta.json."""
import sys, os, math, json
import numpy as np
import bpy, mathutils

R = sys.argv[1]; OUT = sys.argv[2]; os.makedirs(OUT, exist_ok=True)
ONLY = set(sys.argv[sys.argv.index('--only') + 1].split(',')) if '--only' in sys.argv else None
TEST = '--test' in sys.argv
H = R + 'Demo/Art/Hero/Tripo/'
CLIPS = H + 'ArdyClips/'
WPN = {'rifle': ('Kit/Art/Weapons/rifle/v2/rifle_v2.fbx', 'Kit/Art/Weapons/rifle/v2/rifle_v2_base.jpg'),
       'pistol': ('Kit/Art/Weapons/pistol/v2/pistol_v2.fbx', 'Kit/Art/Weapons/pistol/v2/pistol_v2_base.jpg')}

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=H + 'hero_commando.fbx')
arm = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
body = [o for o in bpy.data.objects if o.type == 'MESH']


def material(name, tex, rough=0.75, metal=0.0):
    m = bpy.data.materials.new(name); m.use_nodes = True
    b = m.node_tree.nodes['Principled BSDF']
    t = m.node_tree.nodes.new('ShaderNodeTexImage'); t.image = bpy.data.images.load(tex)
    m.node_tree.links.new(t.outputs['Color'], b.inputs['Base Color'])
    b.inputs['Roughness'].default_value = rough
    b.inputs['Metallic'].default_value = metal
    return m


hm = material('hero', H + 'hero_commando_base_A.jpg')
for o in body:
    for i in range(len(o.data.materials)): o.data.materials[i] = hm

turn = bpy.data.objects.new('turn', None); bpy.context.scene.collection.objects.link(turn)
arm.parent = turn

# стволы: части сетки — дети пустышки gun_<имя>, её начало — точка GripR модели
guns = {}
for g, (fbx, tex) in WPN.items():
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=R + fbx)
    new = [o for o in bpy.data.objects if o not in before]
    gm = material('gun_' + g, R + tex, 0.45, 0.6)
    grip_r = next(o for o in new if o.name.startswith('GripR')).matrix_world.translation.copy()
    grip_l = next(o for o in new if o.name.startswith('GripL')).matrix_world.translation.copy()
    root = bpy.data.objects.new('gun_' + g, None); bpy.context.scene.collection.objects.link(root)
    for o in new:
        if o.type != 'MESH':
            continue
        mw = o.matrix_world.copy()
        o.parent = None
        o.matrix_world = mathutils.Matrix.Translation(-grip_r) @ mw
        o.parent = root
        for i in range(len(o.data.materials)): o.data.materials[i] = gm
    for o in new:
        if o.type != 'MESH': bpy.data.objects.remove(o, do_unlink=True)
    root.hide_render = True
    for o in root.children: o.hide_render = True
    guns[g] = (root, (grip_l - grip_r))           # в модели ствол вдоль −Y, верх +Z

srcs = {}


def source(name):
    if name in srcs: return srcs[name]
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=CLIPS + name + '.fbx')
    new = [o for o in bpy.data.objects if o not in before]
    a = next(o for o in new if o.type == 'ARMATURE')
    for o in new:
        if o is not a: bpy.data.objects.remove(o, do_unlink=True)
    a.parent = turn
    a.hide_render = True
    srcs[name] = a
    return a


# корпус и руки — из клипа оружия (как маска слоя Shoot аниматора пака)
UPPER = ('Spine', 'Neck', 'Head', 'Shoulder', 'Arm', 'Hand', 'ForeArm')


def is_upper(n):
    n = n.replace('mixamorig:', '')
    return any(n.startswith(p) or n.startswith('Left' + p) or n.startswith('Right' + p) for p in UPPER) or 'Hand' in n


def retarget(lower, upper):
    for pb in arm.pose.bones:
        for c in list(pb.constraints): pb.constraints.remove(c)
        src = upper if (upper is not None and is_upper(pb.name)) else lower
        if pb.name not in src.pose.bones: continue
        c = pb.constraints.new('COPY_ROTATION'); c.target = src; c.subtarget = pb.name
        c.target_space = c.owner_space = 'WORLD'
        if pb.name == 'mixamorig:Hips':
            c = pb.constraints.new('COPY_LOCATION'); c.target = lower; c.subtarget = pb.name
            c.target_space = c.owner_space = 'WORLD'


def ground_z():
    dg = bpy.context.evaluated_depsgraph_get()
    zmin = 1e9
    for o in body:
        e = o.evaluated_get(dg); me = e.to_mesh()
        co = np.empty(len(me.vertices) * 3); me.vertices.foreach_get('co', co)
        mw = np.array(e.matrix_world)
        z = (co.reshape(-1, 3) @ mw[:3, :3].T + mw[:3, 3])[:, 2]
        zmin = min(zmin, float(z.min()))
        e.to_mesh_clear()
    return zmin


sc = bpy.context.scene
sc.render.engine = 'CYCLES'; sc.cycles.samples = 8 if TEST else 24; sc.cycles.use_denoising = False
sc.render.resolution_x = sc.render.resolution_y = 512
sc.render.film_transparent = True
sc.world = bpy.data.worlds.new('w'); sc.world.use_nodes = True
sc.world.node_tree.nodes['Background'].inputs['Strength'].default_value = 0.5
cam_d = bpy.data.cameras.new('cam'); cam_d.type = 'ORTHO'; cam_d.ortho_scale = 2.3
cam = bpy.data.objects.new('cam', cam_d); sc.collection.objects.link(cam); sc.camera = cam
EL = math.radians(8.0)
cam.location = (0.0, -10.0 * math.cos(EL), 2.3 / 2 + 10.0 * math.sin(EL) - 0.02)
cam.rotation_euler = (math.pi / 2 - EL, 0.0, 0.0)


def light(name, energy, d):
    l = bpy.data.lights.new(name, 'SUN'); l.energy = energy
    o = bpy.data.objects.new(name, l); sc.collection.objects.link(o)
    o.rotation_euler = mathutils.Vector(d).normalized().to_track_quat('-Z', 'Y').to_euler()


light('key', 3.2, (0.5, 0.8, -0.55)); light('fill', 1.0, (-0.7, 0.4, -0.3)); light('rim', 1.2, (0.0, -0.8, -0.4))

hips = arm.pose.bones['mixamorig:Hips']
ROT = [0.0, 45.0, 90.0, 135.0, 180.0]
FACE0 = float(os.environ.get('RR_FACE0', '0'))


def palm(side):
    """Середина ладони: между запястьем и основанием среднего пальца (мировые координаты)."""
    h = arm.pose.bones['mixamorig:%sHand' % side]
    m = arm.pose.bones.get('mixamorig:%sHandMiddle1' % side)
    a = arm.matrix_world @ h.head
    b = arm.matrix_world @ (m.head if m else h.tail)
    return a.lerp(b, 0.6)


def place_gun(fam):
    for g, (root, _) in guns.items():
        vis = g == fam
        root.hide_render = not vis
        for o in root.children: o.hide_render = not vis
    if fam not in guns: return
    root, gl = guns[fam]
    pr, pl = palm('Right'), palm('Left')
    if fam == 'rifle':
        fwd = (pl - pr)                                  # от правой ладони к левой — вдоль ствола
    else:
        # пистолет — по кисти (запястье → основание среднего пальца): в прицеле пака предплечье идёт вверх на ~35°,
        # а кисть согнута вниз и держит ствол ровно
        fwd = (arm.matrix_world @ arm.pose.bones['mixamorig:RightHandMiddle1'].head) - \
              (arm.matrix_world @ arm.pose.bones['mixamorig:RightHand'].head)
    fwd = fwd.normalized()
    up = mathutils.Vector((0, 0, 1))
    up = (up - fwd * up.dot(fwd)).normalized()
    side = fwd.cross(up)
    # модель: вперёд −Y, верх +Z, правая сторона +X → мир: fwd, up, side
    rot = mathutils.Matrix((side, -fwd, up)).transposed()
    # у винтовки GripL модели — не точно на оси (ниже ствола): поворачиваем так, чтобы GripR→GripL шёл к левой ладони
    if fam == 'rifle':
        cur = (rot @ gl).normalized()
        q = cur.rotation_difference((pl - pr).normalized())
        rot = q.to_matrix() @ rot
    root.matrix_world = mathutils.Matrix.Translation(pr) @ rot.to_4x4()


acts = {}


def freeze(src, f):
    """Поза клипа на кадре f (Unity; дробный) — без действия: кости стоят, пока не заморозим снова."""
    ad = src.animation_data
    if src.name not in acts: acts[src.name] = ad.action
    act = acts[src.name]
    ad.action = act
    if hasattr(ad, 'action_slot') and ad.action_slot is None and len(act.slots):
        ad.action_slot = act.slots[0]
    fb = f + 1.0                                    # ARDY: кадр Unity f = кадр Blender f + 1
    fb = min(max(fb, act.frame_range[0]), act.frame_range[1])
    sc.frame_set(int(math.floor(fb)), subframe=fb - math.floor(fb))
    mats = [pb.matrix_basis.copy() for pb in src.pose.bones]
    ad.action = None
    for pb, m in zip(src.pose.bones, mats): pb.matrix_basis = m


def pose(lower, lf, upper, uf, yaw_deg, center=True, base=None):
    freeze(lower, lf)
    if upper is not None and upper is not lower: freeze(upper, uf)
    turn.location = (0, 0, 0)
    turn.rotation_euler = (0.0, 0.0, math.radians(FACE0 + yaw_deg))
    bpy.context.view_layer.update()
    hw = arm.matrix_world @ hips.head
    x, y = (-hw.x, -hw.y) if center else base
    turn.location = (x, y, 0.0)
    bpy.context.view_layer.update()
    turn.location = (x, y, -ground_z())
    bpy.context.view_layer.update()
    return (x, y)


# семейство: клип корпуса в покое и в прицеле (None — корпус из клипа движения)
FAM = {'rifle': ('h_rifle_lowready', 'h_rifle_aim'), 'pistol': ('h_pistol_lowready', 'h_pistol_aim'), 'none': (None, None)}
RUN = [24.0 * k / 6 for k in range(6)]               # h_run: цикл 0…24
# поза: (имя, клип ног, кадры ног, корпус: 'ready' | 'aim' | None, кадры корпуса)
# DEVLOG #065: ствол во всех позах — к прицелу (клип *_aim), как у игрока в первом лице: в зеркале герой держит оружие
# прямо, а не стволом в пол (раньше стоя, в беге, приседе и прыжке корпус был из *_lowready)
POSES = [
    ('stand', 'h_idle_breathe', [30.0], 'aim', [30.0]),
    ('move', 'h_run', RUN, 'aim', [30.0]),
    ('crouch', 'h_land_hard', [49.5], 'aim', [30.0]),
    ('fire', 'h_idle_breathe', [30.0], 'aim', [30.0]),
    ('air', 'h_jump', [19.5], 'aim', [30.0]),
]
SHARED = [('kick', 'h_kick_push', [31.0], 5), ('die', 'h_death_back', [6.0, 14.0, 22.0, 30.0, 40.0, 54.0, 74.0], 1)]
if TEST:
    POSES = [p for p in POSES if p[0] in ('stand', 'move', 'fire')]
    POSES = [(n, c, f[:2], u, uf[:2]) for n, c, f, u, uf in POSES]
    SHARED = SHARED[:1]

meta = {'families': {}, 'shared': {}}
for fam, (ready, aim) in FAM.items():
    if ONLY and fam not in ONLY: continue
    meta['families'][fam] = []
    for name, clip, lfs, which, ufs in POSES:
        lower = source(clip)
        uclip = (ready if which == 'ready' else aim) if which else None
        upper = source(uclip) if uclip else None
        retarget(lower, upper)
        for k, lf in enumerate(lfs):
            uf = ufs[k % len(ufs)]
            for r in range(5):
                pose(lower, lf, upper, uf, ROT[r])
                place_gun(fam)
                sc.render.filepath = OUT + '/hraw_%s_%s_%02d_%d.png' % (fam, name, k, r)
                bpy.ops.render.render(write_still=True)
        meta['families'][fam].append({'pose': name, 'frames': len(lfs), 'rot': 5})
        print('[hero] %s %s: %d x 5' % (fam, name, len(lfs)), flush=True)
if not ONLY or 'shared' in ONLY:
    for name, clip, lfs, nrot in SHARED:
        lower = source(clip)
        retarget(lower, None)
        base = None
        for k, lf in enumerate(lfs):
            for r in range(nrot):
                yaw = ROT[r] if nrot > 1 else 30.0
                if nrot == 1 and base is None: base = pose(lower, lfs[0], None, 0, yaw, True)
                pose(lower, lf, None, 0, yaw, nrot > 1, base)
                place_gun('none')
                sc.render.filepath = OUT + '/hraw_shared_%s_%02d_%d.png' % (name, k, r)
                bpy.ops.render.render(write_still=True)
        meta['shared'][name] = {'frames': len(lfs), 'rot': nrot}
        print('[hero] %s: %d x %d' % (name, len(lfs), nrot), flush=True)
json.dump(meta, open(OUT + '/hmeta.json', 'w'), indent=1)
print('[hero] done', flush=True)
