"""rr_grenade.py — граната пака ROOFRUN в руках (M15.8, DEVLOG #058): риг Demo/WeaponRigs/GrenadeOwn (руки Manny, граната
Frag: корпус, чека с кольцом, спусковой рычаг) на клипах Start (поднять, выдернуть чеку), Idle (держать) и Throw (бросок).

Как GrenadeAbility пака (поля Player_Arena: packPinAt 0,3 с, packReleaseAt 0,2 с): с 0,3 с клипа Start чека с кольцом
едет в левой руке (её поза относительно hand_l — та, что была в этот момент), в Throw с 0,2 с граната (с рычагом) из руки
ушла — дальше её рисует игра снарядом. Камера и свет — как у стволов (rr_guns.py: FOV 56°, глаз в начале префаба).

Аргументы: корень RoofrunArena/, каталог вывода, [--preview]. Вывод: raw_grenade_<seq>_<kk>.png и meta_grenade_<seq>.json
(тот же вид, что у rr_guns.py — дальше rr_gtiles.py)."""
import sys, os, json
sys.path.insert(0, os.path.dirname(__file__))
import numpy as np
import bpy, mathutils
import rr_unity as U
import rr_render as RR
import rr_gun as GR

R, OUT = sys.argv[1], sys.argv[2]
os.makedirs(OUT, exist_ok=True)
PREVIEW = '--preview' in sys.argv
MX = RR.MX
G = R + 'Demo/WeaponRigs/GrenadeOwn/'
PIN_AT, RELEASE_AT = 0.3, 0.2

bpy.ops.wm.read_factory_settings(use_empty=True)
pf = U.Prefab(G + 'GrenadeRig_Own.prefab')
arms_go = pf.find('Arms')
skin = GR._ArmsSkin(pf, R + 'Demo/Arms/SK_RoofrunArms_Manny.fbx', arms_go, None)
before = set(bpy.data.objects)
bpy.ops.import_scene.fbx(filepath=R + 'Kit/Art/Props/grenade_frag/grenade_frag.fbx')
parts = {}
for o in [o for o in bpy.data.objects if o not in before]:
    if o.type != 'MESH':
        bpy.data.objects.remove(o, do_unlink=True)
        continue
    parts[o.name] = (o, pf.find(o.name, under=pf.find('Frag')), np.array([v.co[:] for v in o.data.vertices]))
    o.parent = None
    o.matrix_world = mathutils.Matrix.Identity(4)
hand_l = pf.find('hand_l', under=arms_go)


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
frag = mat('frag', R + 'Kit/Art/Props/grenade_frag/grenade_frag_base.jpg', 0.5)
me = skin.mesh.data
for i, m in enumerate(me.materials):
    me.materials[i] = {'Glove': glove, 'Sleeve': sleeve}.get(m.name.split('.')[0], metal)
for o, f, ml in parts.values():
    for i in range(len(o.data.materials)):
        o.data.materials[i] = frag

cam = RR.Rig.camera(None, 56.0, (0.0, 0.015, -0.05), 0.0)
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
CLIPS = {n: U.Clip(G + n + '.anim') for n in ('Start', 'Idle', 'Throw')}


def pose(state, t):
    return U.pose(pf, [(arms_go, CLIPS[state], t)])[0]


# чека в левой руке: её поза относительно кисти в момент рывка
w0 = pose('Start', PIN_AT)
PIN_REL = np.linalg.inv(w0[hand_l]) @ w0[parts['Pin'][1]]


def deform(world, state, t):
    RR.twist_fix(pf, arms_go, skin.bind, world)
    v0h = np.c_[skin.v0, np.ones(len(skin.v0))]
    out = np.zeros_like(skin.v0); ws = np.zeros(len(skin.v0))
    for f, ii, ww in skin.w:
        M = MX @ world[f] @ MX @ skin.bind[f]
        out[ii] += ww[:, None] * (v0h[ii] @ M.T)[:, :3]
        ws[ii] += ww
    ok = ws > 0
    out[ok] /= ws[ok, None]; out[~ok] = skin.v0[~ok]
    skin.mesh.data.vertices.foreach_set('co', out.astype(np.float32).ravel())
    skin.mesh.data.update()
    pinned = state != 'Start' or t >= PIN_AT
    gone = state == 'Throw' and t >= RELEASE_AT
    for n, (o, f, ml) in parts.items():
        Wf = world[hand_l] @ PIN_REL if n == 'Pin' and pinned else world[f]
        o.hide_render = gone and n != 'Pin'
        Wm = MX @ Wf @ MX
        v = (Wm[:3, :3] @ ml.T).T + Wm[:3, 3]
        o.data.vertices.foreach_set('co', v.astype(np.float32).ravel())
        o.data.update()


def lin(length, n, end=False):
    return [length * k / ((n - 1) if end else n) for k in range(n)]


SEQ = {
    'equip': [('Start', t) for t in lin(CLIPS['Start'].length, 10, True)],
    'idle': [('Idle', t) for t in lin(CLIPS['Idle'].length, 6)],
    'fire': [('Throw', t) for t in lin(CLIPS['Throw'].length, 10, True)],
}
for name, frames in SEQ.items():
    meta = []
    for k, (state, t) in enumerate(frames):
        deform(pose(state, t), state, t)
        sc.render.filepath = OUT + '/raw_grenade_%s_%02d.png' % (name, k)
        bpy.ops.render.render(write_still=True)
        meta.append({'t': round(t, 4), 'state': state})
    json.dump(meta, open(OUT + '/meta_grenade_%s.json' % name, 'w'), indent=1)
    print('[rr] grenade %s: %d frames' % (name, len(meta)), flush=True)
