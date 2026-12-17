"""rr_game.py — кадры ROOFRUN для игры (M15, ADR-0023): пистолет (все последовательности), пинок ногой, толчок руками.

Аргументы: корень RoofrunArena/, каталог вывода, [--only имя,имя] [--preview] [--part N/M].
Вывод: raw_<seq>_<kk>.png (рендер 1704×960, прозрачный фон) и meta_<seq>.json — по кадру: время клипа, где на экране
дуло (MuzzleBare) и окно выброса (Eject), вспышка (0 — нет, 1 — большая, 2 — малая). Гильза — в самом рендере
(3D: цилиндр 4,5 × 26 мм, латунь; вылет как WeaponHolder.EjectCasing: вправо 2,7, вверх 1,9, назад 0,3 м/с через
0,02 с после выстрела, сила тяжести, кувырок)."""
import sys, os, math, json
sys.path.insert(0, os.path.dirname(__file__))
import bpy, mathutils, numpy as np
from bpy_extras.object_utils import world_to_camera_view
import rr_render as RR, rr_unity as U

R = sys.argv[1]; OUT = sys.argv[2]; os.makedirs(OUT, exist_ok=True)
ONLY = None; PREVIEW = '--preview' in sys.argv; PART = None
for i, a in enumerate(sys.argv):
    if a == '--only': ONLY = set(sys.argv[i + 1].split(','))
    if a == '--part': PART = tuple(int(x) for x in sys.argv[i + 1].split('/'))
W = R + 'Demo/WeaponRigs/'; P = W + 'Pilot/'

rig = RR.Rig(R, W + 'pistol_FPSMC.prefab', R + 'Demo/Arms/SK_RoofrunArms_Manny.fbx', R + 'Kit/Art/Weapons/pistol/v2/pistol_v2.fbx')
pp = U.Prefab(R + 'Arena/Prefabs/Player_Arena.prefab')
eye = pp.find('ViewModel')
grab_node = pp.find('Arms', under=pp.find('GrabArms'))
grab = RR.Skin(pp, R + 'Demo/Arms/SK_RoofrunArms_Manny.fbx', grab_node, eye, twist=True)
leg_top = pp.find('FPLeg', under=pp.find('CameraRoot'))
leg = RR.Skin(pp, R + 'Kit/Art/Leg/Marine/fp_leg_marine.fbx', leg_top, eye)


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
gun = mat('gun', R + 'Kit/Art/Weapons/pistol/v2/pistol_v2_base.jpg', 0.45)
legm = mat('leg', R + 'Kit/Art/Leg/Marine/leg_marine_base.jpg', 0.75)
brass = mat('brass', (0.95, 0.68, 0.22, 1), 0.4, 0.0)       # матовая: металл отражал тёмный фон — гильза выходила чёрной
for me in (rig.arms_mesh.data, grab.mesh.data):
    for i, m in enumerate(me.materials):
        me.materials[i] = {'Glove': glove, 'Sleeve': sleeve}.get(m.name.split('.')[0], metal)
for i in range(len(leg.mesh.data.materials)):
    leg.mesh.data.materials[i] = legm
for n, (o, f, ml) in rig.parts.items():
    for i in range(len(o.data.materials)):
        o.data.materials[i] = gun
bpy.ops.mesh.primitive_cylinder_add(vertices=12, radius=0.0045, depth=0.026)
case = bpy.context.active_object; case.data.materials.append(brass)

cam = rig.camera(48.0, (0.0, -0.02, -0.08), 0.0)
# прицеливание (DEVLOG #060): камера в глаз, угол — aimViewModelFov пистолета пака (46°)
CAM0, AFOV = cam.matrix_world.copy(), 46.0


def set_cam(a):
    cam.data.angle = math.radians(48.0 + (AFOV - 48.0) * a)
    M = CAM0.copy()
    M[0][3], M[1][3], M[2][3] = 0.0, -0.02 * (1 - a), -0.08 * (1 - a)
    cam.matrix_world = M
sc = bpy.context.scene
sc.render.engine = 'CYCLES'; sc.cycles.samples = 8 if PREVIEW else 32; sc.cycles.use_denoising = False
sc.render.resolution_x, sc.render.resolution_y = (852, 480) if '--study' in sys.argv else ((426, 240) if PREVIEW else (1704, 960))
sc.render.film_transparent = True
sc.world = bpy.data.worlds.new('w'); sc.world.use_nodes = True
sc.world.node_tree.nodes['Background'].inputs['Strength'].default_value = 0.45


def light(name, energy, d):
    l = bpy.data.lights.new(name, 'SUN'); l.energy = energy
    o = bpy.data.objects.new(name, l); sc.collection.objects.link(o)
    o.rotation_euler = mathutils.Vector(d).normalized().to_track_quat('-Z', 'Y').to_euler()


light('key', 3.4, (-0.45, -0.75, 0.5)); light('fill', 1.0, (0.6, -0.2, 0.8)); light('rim', 1.4, (0.0, -0.3, -1.0))

arms, body, magn = rig.pf.find('Arms'), rig.pf.find('PackBody'), rig.pf.find('PackMag')
muzzle, eject = rig.pf.find('MuzzleBare'), rig.pf.find('Eject')
cache = {}


def C(n, d=P):
    if (d, n) not in cache: cache[(d, n)] = U.Clip(d + n + '.anim')
    return cache[(d, n)]


def smooth(x):
    x = min(1.0, max(0.0, x)); return x * x * (3 - 2 * x)


def hump(x):
    return math.sin(min(1.0, max(0.0, x)) * math.pi)


def screen(p_unity):
    v = MXv(p_unity)
    c = world_to_camera_view(sc, cam, mathutils.Vector(v))
    return [round(c.x, 5), round(1.0 - c.y, 5), round(c.z, 4)]


def MXv(p):
    return (-p[0], p[1], p[2])


def show(objs):
    for o in (rig.arms_mesh, grab.mesh, leg.mesh, case, *[v[0] for v in rig.parts.values()]):
        o.hide_render = o not in objs


GUN = [rig.arms_mesh, *[v[0] for v in rig.parts.values()]]

# ---- последовательности пистолета: (клипы, время, опускание) ----
FIRE_T = [0.0, 0.017, 0.033, 0.05, 0.083, 0.117, 0.167, 0.25, 0.35, 0.5]


def lin(length, n, end=False):
    return [length * k / ((n - 1) if end else n) for k in range(n)]


def pistol(arms_clip, body_clip=None, mag_clip=None, times=(), lower=0.0, ease=0.3, shot=False):
    c = C(arms_clip)
    fr = []
    for t in times:
        L = [(arms, c, t)]
        if body_clip: L.append((body, C(body_clip), t))
        if mag_clip: L.append((magn, C(mag_clip), t))
        fr.append(dict(t=t, layers=L, lower=lower * smooth(t / ease) * smooth((c.length - t) / ease), shot=shot))
    return fr


SEQ = {
    'equip':     pistol('pistol_Equip_arms', 'pistol_Equip_body', times=lin(0.74, 10, True)),
    'idle':      pistol('pistol_Idle_arms', times=lin(3.3, 8)),
    'idle_empty': [dict(f, layers=f['layers'] + [(body, C('pistol_FireLast_body'), 0.68)]) for f in pistol('pistol_Idle_arms', times=lin(3.3, 8))],
    'fire':      pistol('pistol_Fire_shot', 'pistol_Fire_body', times=FIRE_T, shot=True),
    'fire2':     pistol('pistol_Fire2_shot', 'pistol_Fire2_body', times=FIRE_T, shot=True),
    'fire3':     pistol('pistol_Fire3_shot', 'pistol_Fire3_body', times=FIRE_T, shot=True),
    'firelast':  pistol('pistol_Fire_shot', 'pistol_FireLast_body', times=FIRE_T, shot=True),
    'reload_empty': pistol('pistol_ReloadEmpty_arms', 'pistol_ReloadEmpty_body', 'pistol_ReloadEmpty_mag', times=lin(2.12, 26), lower=0.07),
    'reload':    pistol('pistol_ReloadTactical_arms', None, 'pistol_ReloadTactical_mag', times=lin(1.72, 21), lower=0.07),
    'inspect':   pistol('pistol_Inspect_Twirl', times=lin(3.0, 24), lower=0.05),
}

# ---- пинок (KickAbility: ключи «на земле», нога Carrier marine, оружие уходит вниз) ----
KEYS = [(0.00, 0, 0, 0), (0.15, 104, 120, 4), (0.25, 88, 6, 22), (0.35, 86, 4, 22), (0.47, 100, 85, 6), (0.62, 0, 0, 0)]
KDUR = 0.62


def ksample(t, col):
    if t <= KEYS[0][0]: return KEYS[0][col]
    for i in range(1, len(KEYS)):
        if t > KEYS[i][0]: continue
        u = (t - KEYS[i - 1][0]) / max(1e-4, KEYS[i][0] - KEYS[i - 1][0])
        e = (1 - (1 - u) ** 3) if i == 2 else smooth(u)
        return KEYS[i - 1][col] + (KEYS[i][col] - KEYS[i - 1][col]) * e
    return KEYS[-1][col]


w0 = U.pose(pp, [])[0]
thigh, shin, foot = (pp.find(n, under=leg_top) for n in ('Leg_Thigh', 'Leg_Shin', 'Leg_Foot'))
right = w0[pp.root[0]][:3, 0] / np.linalg.norm(w0[pp.root[0]][:3, 0])
ax = {f: np.linalg.inv(w0[pp.tf[f]['father']][:3, :3]) @ right for f in (thigh, shin, foot)}
for f in ax: ax[f] /= np.linalg.norm(ax[f])
camfx = pp.find('CameraFX')
SHOW_OFF = np.array([float(x) for x in os.environ.get('RR_SHOW', '-0.04,0.58,-0.30').split(',')])
DIP = float(os.environ.get('RR_DIP', '20'))
LEG_SCALE = float(os.environ.get('RR_LS', '1.6'))


def kick_over(t):
    hip, knee, toes = ksample(t, 1), ksample(t, 2), ksample(t, 3)
    sh = smooth(min(t / 0.12, (KDUR - t) / 0.15))
    o = {}
    d = pp.tf[leg_top]
    o[leg_top] = U.trs(np.array(d['p']) + SHOW_OFF * sh, d['q'])
    for f, a in ((thigh, -hip), (shin, knee), (foot, -toes)):
        d = pp.tf[f]
        M = U.trs(d['p'], d['q'], d['s'])
        M[:3, :3] = RR._axis_angle(ax[f], math.radians(a)) @ M[:3, :3]
        if f == thigh:
            M[:3, :3] *= LEG_SCALE          # нога крупнее (сапог в кадре, как в спрайтовых шутерах)
        o[f] = M
    o[camfx] = U.trs((0, 0, 0), U.euler_zxy((DIP * sh, 0, 0)))     # взгляд на 10° вниз к пинку (нога в кадр)
    return o


KICK = []
for t in ([0.2, 0.3] if os.environ.get('RR_KT') else lin(KDUR, 12)):
    lb = smooth(hump(t / KDUR) * 0.8)
    KICK.append(dict(t=t, layers=[(arms, C('pistol_Idle_arms'), t)], lower=0.0,
                     ext=((0.04 * lb, -0.26 * lb, -0.06 * lb), (38 * lb, -12 * lb, 30 * lb)), leg=kick_over(t)))
SEQ['kick'] = KICK

# ---- толчок руками (захват: GrabDown → GrabShove → GrabEscape), пистолет убран ----
G = W + 'Grab/'
SHOVE = []
# руки поднимаются снизу (поза начала GrabEscape, ниже на 25 и 12 см), толчок ладонями вперёд (GrabEscape 0…0,2 с),
# руки уходят вниз (та же поза толчка, ниже на 12 и 25 см); «когтистая» часть клипа (захват рубашки) не берётся
gd = pp.tf[grab_node]


def low(dy, dz=0.0):
    return {grab_node: U.trs(np.array(gd['p']) + np.array([0.0, -dy, dz]), gd['q'], gd['s'])}


for t, dy in ((0.0, 0.25), (0.0, 0.12), (0.0, 0.0), (0.05, 0.0), (0.1, 0.0), (0.15, 0.0), (0.2, 0.0), (0.2, 0.12), (0.2, 0.25)):
    SHOVE.append(dict(t=t, clip='GrabEscape', grab=[(grab_node, C('GrabEscape', G), t)], over=low(dy)))
SEQ['shove'] = SHOVE
# прицеливание (DEVLOG #060): к глазу (4 кадра: поза Idle к линии взгляда), у глаза (4), выстрел у глаза (8)
SEQ['aim_in'] = [dict(f, aim=smooth(a)) for f, a in zip(pistol('pistol_Idle_arms', times=[0.0] * 4), (0.2, 0.42, 0.64, 0.84))]
SEQ['aim'] = [dict(f, aim=1.0) for f in pistol('pistol_AimIdle_arms', times=lin(C('pistol_AimIdle_arms').length, 4))]
SEQ['aim_fire'] = [dict(f, aim=1.0) for f in pistol('pistol_FireAim_shot', 'pistol_FireAim_body', times=FIRE_T, shot=True)]

todo = [k for k in SEQ if ONLY is None or k in ONLY]
if PART:
    todo = todo[PART[0]::PART[1]]
for name in todo:
    meta = []
    shot0 = None
    for k, fr in enumerate(SEQ[name]):
        if 'grab' in fr:
            show([grab.mesh])
            grab.apply(fr['grab'], fr.get('over'))
            m = {'t': fr['t'], 'clip': fr['clip']}
        else:
            objs = list(GUN)
            set_cam(fr.get('aim', 0.0))
            w2 = rig.apply(fr['layers'], fr['lower'], fr.get('ext'), aim=fr.get('aim', 0.0))
            if 'leg' in fr:
                # только нога: оружие на время пинка уводит вниз сам HUD (общий для всех стволов)
                leg.apply([], fr['leg']); objs = [leg.mesh]
            m = {'t': fr['t'], 'muzzle': screen(w2[muzzle][:3, 3]), 'eject': screen(w2[eject][:3, 3])}
            if fr.get('shot'):
                if shot0 is None:
                    shot0 = (np.array(MXv(w2[eject][:3, 3])), (MX3 := np.diag([-1.0, 1.0, 1.0])) @ w2[eject][:3, :3] @ MX3)
                m['flash'] = 1 if fr['t'] < 0.01 else (2 if fr['t'] < 0.03 else 0)
                tc = fr['t'] - 0.02
                if tc > 0:
                    p0, R0 = shot0
                    v = np.array([-2.7, 1.9, -0.3]); g = np.array([0, -9.81, 0])
                    p = p0 + v * tc + 0.5 * g * tc * tc
                    c = world_to_camera_view(sc, cam, mathutils.Vector(p))
                    if -0.1 < c.x < 1.1 and -0.1 < c.y < 1.1:
                        ang = 2 * math.pi * 14 * tc
                        Rm = R0 @ RR._axis_angle(np.array([0.0, 0.0, 1.0]), math.pi / 2) @ RR._axis_angle(np.array([1.0, 0, 0]), ang)
                        M = np.eye(4); M[:3, :3] = Rm; M[:3, 3] = p
                        case.matrix_world = mathutils.Matrix(M.tolist())
                        objs.append(case)
                        m['case'] = [round(c.x, 4), round(1 - c.y, 4)]
            show(objs)
        p = OUT + '/raw_%s_%02d.png' % (name, k)
        sc.render.filepath = p
        bpy.ops.render.render(write_still=True)
        meta.append(m)
    json.dump(meta, open(OUT + '/meta_%s.json' % name, 'w'), indent=1)
    print('[rr] %s: %d frames' % (name, len(meta)), flush=True)
print('[rr] done', flush=True)
