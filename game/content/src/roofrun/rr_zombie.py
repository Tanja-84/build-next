"""rr_zombie.py — зомби ROOFRUN (модель Tripo + клипы ARDY z_*, оба на скелете Mixamo) → кадры спрайта: 5 ракурсов
(как ROT5 движка: 0 — анфас, 1 — ¾ вправо, 2 — профиль вправо, 3 — ¾ спиной, 4 — спина; 5…7 — отражение) или один
ракурс (гибель). Ортокамера чуть сверху (8°), свет — от камеры (у спрайта освещение не зависит от поворота),
кадр 512×512 → тайл 128×128 (rr_tiles: down4), ноги у нижнего края, корень — по центру.

Виды (DEVLOG #059): у каждого свои клипы ходьбы, бега, удара, крика и гибели (KINDS); бег, захват (держит и кусает
в шею) и «отброшен» — у всех; у тяжёлого (Brute) — клипы *_heavy. Клипы vid_* пака (видеозахват, лицензия только
некоммерческая) не берутся.

Аргументы: корень RoofrunArena/, вид (Office, Paramedic, YoungWoman, Soldier, Brute; DEVLOG #062 — OldWoman: ползун),
выход, [--only имя,…] [--test].
Вывод: zraw_<poza>_<kk>_<r>.png (r — ракурс 0…4) и zmeta.json."""
import sys, os, math, json
import bpy, mathutils

R = sys.argv[1]; KIND = sys.argv[2]; OUT = sys.argv[3]; os.makedirs(OUT, exist_ok=True)
ONLY = set(sys.argv[sys.argv.index('--only') + 1].split(',')) if '--only' in sys.argv else None
TEST = '--test' in sys.argv
Z = R + 'Demo/Art/Zombie/Tripo/'
ANIM = Z + 'AnimLib/'

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=Z + '%s/zombie_%s.fbx' % (KIND, KIND.lower()))
arm = next(o for o in bpy.data.objects if o.type == 'ARMATURE')
body = [o for o in bpy.data.objects if o.type == 'MESH']

m = bpy.data.materials.new('zbody'); m.use_nodes = True
b = m.node_tree.nodes['Principled BSDF']
t = m.node_tree.nodes.new('ShaderNodeTexImage'); t.image = bpy.data.images.load(Z + '%s/zombie_%s_base.jpg' % (KIND, KIND.lower()))
m.node_tree.links.new(t.outputs['Color'], b.inputs['Base Color'])
b.inputs['Roughness'].default_value = 0.8
eyes = bpy.data.materials.new('zeyes'); eyes.use_nodes = True
eyes.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = (0.75, 0.72, 0.5, 1)
for o in body:
    for i, mm in enumerate(o.data.materials):
        o.data.materials[i] = eyes if mm and mm.name.startswith('eyes') else m

# Ретаргетинг: у скелета клипов ARDY другая поза покоя, поэтому локальные повороты костей не переносятся. Кость зомби
# копирует мировой поворот одноимённой кости клипа (у Mixamo оси костей одинаковы), бёдра — и положение; оба скелета
# — дети одного «поворотного» Empty (ракурс), поэтому копия в мировых координатах поворачивается вместе с ним.
turn = bpy.data.objects.new('turn', None); bpy.context.scene.collection.objects.link(turn)
arm.parent = turn
srcs = {}


def source(name):
    if name in srcs: return srcs[name]
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=ANIM + name + '.fbx')
    new = [o for o in bpy.data.objects if o not in before]
    a = next(o for o in new if o.type == 'ARMATURE')
    for o in new:
        if o is not a: bpy.data.objects.remove(o, do_unlink=True)
    a.parent = turn
    a.hide_render = True
    srcs[name] = a
    return a


def action(name):
    return source(name).animation_data.action


def retarget(src):
    for pb in arm.pose.bones:
        for c in list(pb.constraints): pb.constraints.remove(c)
        if pb.name not in src.pose.bones: continue
        c = pb.constraints.new('COPY_ROTATION'); c.target = src; c.subtarget = pb.name
        c.target_space = c.owner_space = 'WORLD'
        if pb.name == 'mixamorig:Hips':
            c = pb.constraints.new('COPY_LOCATION'); c.target = src; c.subtarget = pb.name
            c.target_space = c.owner_space = 'WORLD'


import numpy as np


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
# камера смотрит вдоль +Y (зомби лицом к −Y смотрит на неё), чуть сверху; низ кадра — на земле
cam.location = (0.0, -10.0 * math.cos(EL), 2.3 / 2 + 10.0 * math.sin(EL) - 0.02)
cam.rotation_euler = (math.pi / 2 - EL, 0.0, 0.0)


def light(name, energy, d):
    l = bpy.data.lights.new(name, 'SUN'); l.energy = energy
    o = bpy.data.objects.new(name, l); sc.collection.objects.link(o)
    o.rotation_euler = mathutils.Vector(d).normalized().to_track_quat('-Z', 'Y').to_euler()


light('key', 3.2, (0.5, 0.8, -0.55)); light('fill', 1.0, (-0.7, 0.4, -0.3)); light('rim', 1.2, (0.0, -0.8, -0.4))

hips = arm.pose.bones.get('mixamorig:Hips')
# ракурс r: зомби повёрнут так, что камера видит 0 — анфас, 2 — профиль лицом вправо по кадру, 4 — спину
ROT = [0.0, 45.0, 90.0, 135.0, 180.0]
FACE0 = float(os.environ.get('RR_FACE0', '0'))


# DEVLOG #062: клипы «на земле» (захват ноги, укус) сняты повёрнутыми на 90° относительно ползания
CLIP_YAW = {'z_ground_grab_leg': -90.0, 'z_ground_bite_leg': -90.0}
cur_clip = [None]


def pose(src, frame, yaw_deg, center=True, base=None):
    sc.frame_set(int(round(frame)))
    turn.location = (0, 0, 0)
    turn.rotation_euler = (0.0, 0.0, math.radians(FACE0 + yaw_deg + CLIP_YAW.get(cur_clip[0], 0.0)))
    bpy.context.view_layer.update()
    hw = arm.matrix_world @ hips.head
    x, y = (-hw.x, -hw.y) if center else base
    turn.location = (x, y, 0.0)
    bpy.context.view_layer.update()
    turn.location = (x, y, -ground_z())         # ноги (или тело на полу) — на земле
    bpy.context.view_layer.update()
    return (x, y)


# позы: (имя, клип, кадры клипа, ракурсов, центровать)
def frames_of(name, n, start_frac=0.0, end_frac=1.0):
    a = action(name)
    f0, f1 = a.frame_range
    return [f0 + (f1 - f0) * (start_frac + (end_frac - start_frac) * k / n) for k in range(n)]


def frames_at(name, fracs):
    f0, f1 = action(name).frame_range
    return [f0 + (f1 - f0) * x for x in fracs]


# клипы вида: ходьба, бег, удар (окно клипа для 4 поз: удар — на 3-й), крик, гибель, захват, «отброшен»
KINDS = {
    'Office':     dict(walk='z_shamble_hunched', run='z_sprint_hunched', attack=('z_attack_claw', 0.15, 0.75),
                       alert='z_alert_scream', die='z_death_backward', grab='z_grab_hold_neckbite', shoved='z_grab_shoved_off'),
    'Paramedic':  dict(walk='z_shamble_hunched', run='z_sprint_hunched', attack=('z_attack_lunge', 0.1, 0.7),
                       alert='z_alert_scream', die='z_death_forward', grab='z_grab_hold_neckbite', shoved='z_grab_shoved_off'),
    'YoungWoman': dict(walk='z_shamble_stiff_b', run='z_sprint_flail', attack=('z_attack_claw', 0.15, 0.75),
                       alert='z_alert_scream', die='z_death_knees', grab='z_grab_hold_neckbite', shoved='z_grab_shoved_off'),
    'Soldier':    dict(walk='z_shamble_drag', run='z_sprint_hunched', attack=('z_attack_claw', 0.15, 0.75),
                       alert='z_alert_rage', die='z_death_backward_b', grab='z_grab_hold_neckbite', shoved='z_grab_shoved_off'),
    'Brute':      dict(walk='z_shamble_stiff_b', run='z_sprint_hunched', attack=('z_attack_smash', 0.1, 0.7),
                       alert='z_alert_rage', die='z_death_forward_heavy', grab='z_grab_hold_neckbite_heavy',
                       shoved='z_grab_shoved_off_heavy'),
}
# DEVLOG #062: ползун (OldWoman) — только на брюхе: ползёт (z_crawl_belly), хватает за ногу (z_ground_grab_leg),
# держит и кусает (z_ground_bite_leg), гибель — переворот на спину (z_roll_back_to_belly задом наперёд, один ракурс)
CRAWLER = dict(crawl='z_crawl_belly', grab='z_ground_grab_leg', bite='z_ground_bite_leg', die='z_roll_back_to_belly')
if KIND == 'OldWoman':
    C = CRAWLER
    PLAN = [
        ('crawl', C['crawl'], frames_of(C['crawl'], 6), 5, True),
        ('grab', C['grab'], frames_at(C['grab'], [0.2, 0.45, 0.7]), 5, True),
        ('bite', C['bite'], frames_at(C['bite'], [0.15, 0.45, 0.75]), 5, True),
        ('die', C['die'], frames_at(C['die'], [0.95, 0.72, 0.5, 0.28, 0.05]), 1, True),
    ]
    if TEST:
        PLAN = [(n, c, f[:1], r, ce) for n, c, f, r, ce in PLAN]
    KINDS['OldWoman'] = None
K = KINDS[KIND] if KIND != 'OldWoman' else None
atk, a0, a1 = K['attack'] if K else (None, 0, 0)
PLAN = PLAN if K is None else [
    ('walk', K['walk'], frames_of(K['walk'], 6), 5, True),
    ('attack', atk, frames_of(atk, 4, a0, a1), 5, True),
    ('pain', 'z_hit_front', frames_of('z_hit_front', 1, 0.3, 0.3), 5, True),
    ('alert', K['alert'], frames_of(K['alert'], 1, 0.45, 0.45), 5, True),
    ('die', K['die'], frames_of(K['die'], 6, 0.05, 1.0) + [action(K['die']).frame_range[1]], 1, True),
    # DEVLOG #059: бег (6 поз цикла), захват — вцепился, тянется, кусает (3 позы), «отброшен» — 2 позы
    ('run', K['run'], frames_of(K['run'], 6), 5, True),
    ('grab', K['grab'], frames_at(K['grab'], [0.12, 0.38, 0.62]), 5, True),
    ('shoved', K['shoved'], frames_at(K['shoved'], [0.22, 0.55]), 5, True),
]
if TEST and K is not None:
    PLAN = [(n, c, f[:1] if n != 'grab' else f, r, ce) for n, c, f, r, ce in PLAN if n in ('walk', 'run', 'grab', 'shoved')]

meta = {}
for name, clip, frs, nrot, center in PLAN:
    if ONLY and name not in ONLY: continue
    src = source(clip)
    retarget(src)
    cur_clip[0] = clip
    meta[name] = {'clip': clip, 'frames': frs, 'rot': nrot}
    base = None
    for k, f in enumerate(frs):
        for r in range(nrot):
            # гибель — один ракурс (¾ спереди), тело остаётся там, где стоял зомби (центр — по первому кадру)
            yaw = ROT[r] if nrot > 1 else 30.0
            if not center and base is None:
                base = pose(src, frs[0], yaw, True)
            pose(src, f, yaw, center, base)
            sc.render.filepath = OUT + '/zraw_%s_%02d_%d.png' % (name, k, r)
            bpy.ops.render.render(write_still=True)
    print('[z] %s: %d x %d' % (name, len(frs), nrot), flush=True)
json.dump(meta, open(OUT + '/zmeta.json', 'w'), indent=1)
print('[z] done', flush=True)
